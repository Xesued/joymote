#!/usr/bin/env python3
"""
JoyMote — Pure-Python Watertight Binary STL Generator
Generates 3 ready-to-slice STL files for the Arduino Nano ESP32 arcade enclosure:
  - joymote_top_plate.stl  (214 x 136 x 12 mm, prints face-down, no supports)
  - joymote_body.stl       (214 x 136 x 52 mm, prints bottom-down, no supports)
  - joymote_nano_clip.stl  (27.6 x 12 x 8 mm, Nano ESP32 retainer bracket)

Zero external dependencies — uses standard library math/struct only.
"""

import math
import os
import struct
from collections import Counter

OUT_DIR = os.path.dirname(os.path.abspath(__file__))

# ============================================================================
# Dimensions (mm) — matches joymote_enclosure.scad
# ============================================================================
BOX_W = 216.0
BOX_D = 136.0
BOX_H = 56.0
CORNER_R = 10.0
WALL = 3.5
FLOOR_T = 3.5
TOP_T = 4.0
BODY_H = BOX_H - TOP_T  # 52.0 mm

BTN_HOLE_D = 28.5
JOY_HOLE_D = 24.5
JOY_CX, JOY_CY = 54.0, 66.0
JOY_MOUNT_X, JOY_MOUNT_Y = 84.0, 40.0
JOY_SCREW_D = 4.4

BTN_COORDS = [
    (122.0, 84.0),  # BTN 1 (OK / hold Play-Pause)
    (156.0, 90.0),  # BTN 2 (Volume Up)
    (190.0, 86.0),  # BTN 3 (Samsung Mode LED / 2s Power)
    (119.0, 48.0),  # BTN 4 (Back / hold Home)
    (153.0, 54.0),  # BTN 5 (Volume Down)
    (187.0, 50.0),  # BTN 6 (Insignia Mode LED / 2s Power)
]

ENC_CX, ENC_CY = 192.0, 117.0
ENC_HOLE_D = 7.3

IR_X = BOX_W / 2.0
IR_Z = 34.0
IR_WIN = 5.6  # 5.6 x 5.6 mm square/snug window for 5 mm IR LED (support-free!)

NANO_W = 18.6
NANO_L = 45.6
NANO_CX = BOX_W / 2.0
NANO_RAIL_H = 8.0
USBC_W = 14.0
USBC_H = 9.0
USBC_Z = FLOOR_T + NANO_RAIL_H + 2.5  # 14.0 mm center

SCREW_XY = [
    (11.0, 11.0),
    (BOX_W / 2.0, 11.0),
    (BOX_W - 11.0, 11.0),
    (11.0, BOX_D - 11.0),
    (BOX_W / 2.0, BOX_D - 11.0),
    (BOX_W - 11.0, BOX_D - 11.0),
]
BOSS_OD = 9.0
M3_PILOT_D = 2.8
M3_CLEAR_D = 3.4
M3_CBORE_D = 6.4


# ============================================================================
# 2D Polygon Primitives & Triangulation (Bridge-Cut + Ear Clipping)
# ============================================================================
def signed_area(poly):
    a = 0.0
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]
        x2, y2 = poly[(i + 1) % n]
        a += x1 * y2 - x2 * y1
    return 0.5 * a


def rounded_rect(x0, y0, w, d, r, segs_per_corner=10):
    """Returns CCW rounded rectangle vertices."""
    r = max(0.0, min(r, w / 2.0 - 0.01, d / 2.0 - 0.01))
    if r <= 0.01:
        return [(x0, y0), (x0 + w, y0), (x0 + w, y0 + d), (x0, y0 + d)]
    pts = []
    corners = [
        (x0 + w - r, y0 + r, -math.pi / 2, 0.0),
        (x0 + w - r, y0 + d - r, 0.0, math.pi / 2),
        (x0 + r, y0 + d - r, math.pi / 2, math.pi),
        (x0 + r, y0 + r, math.pi, 1.5 * math.pi),
    ]
    for cx, cy, a0, a1 in corners:
        for k in range(segs_per_corner + 1):
            ang = a0 + (a1 - a0) * (k / segs_per_corner)
            pts.append((cx + r * math.cos(ang), cy + r * math.sin(ang)))
    # Remove near-duplicates
    out = []
    for p in pts:
        if not out or math.hypot(p[0] - out[-1][0], p[1] - out[-1][1]) > 1e-6:
            out.append(p)
    if len(out) > 1 and math.hypot(out[0][0] - out[-1][0], out[0][1] - out[-1][1]) < 1e-6:
        out.pop()
    return out


def circle_poly(cx, cy, diameter, segs=36, cw=False):
    r = diameter / 2.0
    # Slight deterministic phase offset avoids exact horizontal ray collinearities between holes
    phase = ((cx * 0.173 + cy * 0.291) % 1.0) * (2.0 * math.pi / segs)
    pts = []
    for i in range(segs):
        ang = phase + 2.0 * math.pi * i / segs
        if cw:
            ang = -ang
        pts.append((cx + r * math.cos(ang), cy + r * math.sin(ang)))
    return pts


def _cross(o, a, b):
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])


def _point_in_tri(p, a, b, c):
    c1 = _cross(a, b, p)
    c2 = _cross(b, c, p)
    c3 = _cross(c, a, p)
    return (c1 >= -1e-9 and c2 >= -1e-9 and c3 >= -1e-9) or (
        c1 <= 1e-9 and c2 <= 1e-9 and c3 <= 1e-9
    )


def _merge_hole(outer, hole):
    """Merge a CW hole into a CCW outer polygon via a mutually visible bridge (Eberly's method)."""
    # Rightmost vertex of hole
    h_idx = max(range(len(hole)), key=lambda i: (hole[i][0], hole[i][1]))
    M = hole[h_idx]

    # Raycast +X from M to find closest intersection with outer edges (including exact vertex hits)
    best_x = float("inf")
    best_edge = -1
    best_vertex = -1
    n = len(outer)
    for i in range(n):
        p1 = outer[i]
        p2 = outer[(i + 1) % n]
        # Exact vertex hit on +X ray
        if abs(p1[1] - M[1]) < 1e-9 and p1[0] > M[0] + 1e-9:
            if p1[0] < best_x:
                best_x = p1[0]
                best_vertex = i
                best_edge = -1
        # Proper edge crossing
        if (p1[1] <= M[1] < p2[1]) or (p2[1] <= M[1] < p1[1]):
            t = (M[1] - p1[1]) / (p2[1] - p1[1])
            ix = p1[0] + t * (p2[0] - p1[0])
            if ix > M[0] + 1e-9 and ix < best_x:
                best_x = ix
                best_edge = i
                best_vertex = -1

    if best_vertex != -1:
        p_idx = best_vertex
    elif best_edge == -1:
        p_idx = min(range(n), key=lambda i: math.hypot(outer[i][0] - M[0], outer[i][1] - M[1]))
    else:
        best_pt = (best_x, M[1])
        e1 = best_edge
        e2 = (best_edge + 1) % n
        cand_idx = e1 if outer[e1][0] >= outer[e2][0] else e2
        P = outer[cand_idx]

        # Check all outer vertices inside triangle (M, best_pt, P)
        best_ang = float("inf")
        best_dist = float("inf")
        chosen = cand_idx
        for i in range(n):
            R = outer[i]
            if R == P or R == M:
                continue
            if R[0] < M[0] - 1e-9:
                continue
            if _point_in_tri(R, M, best_pt, P):
                ang = abs(math.atan2(R[1] - M[1], R[0] - M[0]))
                dist = math.hypot(R[0] - M[0], R[1] - M[1])
                if ang < best_ang - 1e-9 or (abs(ang - best_ang) < 1e-9 and dist < best_dist):
                    best_ang = ang
                    best_dist = dist
                    chosen = i
        p_idx = chosen

    # Splice hole into outer at p_idx <-> h_idx
    hole_rot = hole[h_idx:] + hole[:h_idx] + [hole[h_idx]]
    return outer[: p_idx + 1] + hole_rot + outer[p_idx:]


def triangulate_polygon_with_holes(outer_ccw, holes_cw):
    """Returns list of (p0, p1, p2) CCW 2D triangles."""
    poly = list(outer_ccw)
    if signed_area(poly) < 0:
        poly.reverse()

    # Sort holes from rightmost max-X to leftmost so bridges never cross earlier holes
    sorted_holes = []
    for h in holes_cw:
        hl = list(h)
        if signed_area(hl) > 0:
            hl.reverse()
        max_x = max(p[0] for p in hl)
        sorted_holes.append((max_x, hl))
    sorted_holes.sort(key=lambda item: -item[0])

    for _, hl in sorted_holes:
        poly = _merge_hole(poly, hl)

    # Ear clipping on merged simple polygon
    idxs = list(range(len(poly)))
    tris = []
    guard = 0
    max_guard = len(idxs) * len(idxs) + 100

    while len(idxs) > 3 and guard < max_guard:
        guard += 1
        clipped = False
        m = len(idxs)
        for i in range(m):
            i_prev = idxs[(i - 1) % m]
            i_curr = idxs[i]
            i_next = idxs[(i + 1) % m]
            a, b, c = poly[i_prev], poly[i_curr], poly[i_next]
            if _cross(a, b, c) <= 1e-10:
                continue
            # Ensure no other vertex is inside triangle (a, b, c)
            has_inside = False
            for j in idxs:
                if j in (i_prev, i_curr, i_next):
                    continue
                p = poly[j]
                if p == a or p == b or p == c:
                    continue
                if _point_in_tri(p, a, b, c):
                    has_inside = True
                    break
            if not has_inside:
                tris.append((a, b, c))
                idxs.pop(i)
                clipped = True
                break
        if not clipped:
            # Degenerate collinear ear fallback
            for i in range(len(idxs)):
                i_prev = idxs[(i - 1) % len(idxs)]
                i_curr = idxs[i]
                i_next = idxs[(i + 1) % len(idxs)]
                a, b, c = poly[i_prev], poly[i_curr], poly[i_next]
                if abs(_cross(a, b, c)) <= 1e-10:
                    idxs.pop(i)
                    clipped = True
                    break
            if not clipped:
                break

    if len(idxs) == 3:
        a, b, c = poly[idxs[0]], poly[idxs[1]], poly[idxs[2]]
        if _cross(a, b, c) > 1e-10:
            tris.append((a, b, c))

    return tris


# ============================================================================
# 3D Extrusion & Mesh Helpers
# ============================================================================
def extrude_2d(outer_ccw, holes_cw, z0, z1):
    """Returns list of 3D triangles ((x,y,z), (x,y,z), (x,y,z)) forming a watertight shell."""
    outer = list(outer_ccw)
    if signed_area(outer) < 0:
        outer.reverse()
    holes = []
    for h in holes_cw:
        hl = list(h)
        if signed_area(hl) > 0:
            hl.reverse()
        holes.append(hl)

    tris_2d = triangulate_polygon_with_holes(outer, holes)
    tris_3d = []

    # Top (z1, CCW) and Bottom (z0, CW)
    for a, b, c in tris_2d:
        tris_3d.append(((a[0], a[1], z1), (b[0], b[1], z1), (c[0], c[1], z1)))
        tris_3d.append(((a[0], a[1], z0), (c[0], c[1], z0), (b[0], b[1], z0)))

    # Side walls for outer (CCW -> outward normals) and holes (CW -> inward normals)
    for loop in [outer] + holes:
        n = len(loop)
        for i in range(n):
            p1 = loop[i]
            p2 = loop[(i + 1) % n]
            v1_b = (p1[0], p1[1], z0)
            v2_b = (p2[0], p2[1], z0)
            v2_t = (p2[0], p2[1], z1)
            v1_t = (p1[0], p1[1], z1)
            tris_3d.append((v1_b, v2_b, v2_t))
            tris_3d.append((v1_b, v2_t, v1_t))

    return tris_3d


def box_mesh(x0, y0, z0, w, d, h):
    outer = [(x0, y0), (x0 + w, y0), (x0 + w, y0 + d), (x0, y0 + d)]
    return extrude_2d(outer, [], z0, z0 + h)


def tube_mesh(cx, cy, od, id_inner, z0, z1, segs=36):
    outer = circle_poly(cx, cy, od, segs=segs, cw=False)
    holes = [circle_poly(cx, cy, id_inner, segs=segs, cw=True)] if id_inner > 0 else []
    return extrude_2d(outer, holes, z0, z1)


def verify_shell(tris, label):
    """Checks that every half-edge has an exact opposite half-edge and positive volume."""
    def q(v):
        return (round(v[0], 4), round(v[1], 4), round(v[2], 4))

    edges = Counter()
    vol = 0.0
    for a, b, c in tris:
        qa, qb, qc = q(a), q(b), q(c)
        edges[(qa, qb)] += 1
        edges[(qb, qc)] += 1
        edges[(qc, qa)] += 1
        vol += (
            a[0] * (b[1] * c[2] - b[2] * c[1])
            + a[1] * (b[2] * c[0] - b[0] * c[2])
            + a[2] * (b[0] * c[1] - b[1] * c[0])
        ) / 6.0

    bad = sum(1 for (u, v), cnt in edges.items() if edges[(v, u)] != cnt)
    if bad != 0 or vol <= 0:
        raise RuntimeError(f"Mesh check failed for {label}: bad_edges={bad}, vol={vol:.2f}")
    return vol


def write_binary_stl(path, tris):
    header = b"JoyMote 3D-Printable Enclosure (Arduino Nano ESP32)".ljust(80, b"\x00")[:80]
    with open(path, "wb") as f:
        f.write(header)
        f.write(struct.pack("<I", len(tris)))
        for a, b, c in tris:
            ux, uy, uz = b[0] - a[0], b[1] - a[1], b[2] - a[2]
            vx, vy, vz = c[0] - a[0], c[1] - a[1], c[2] - a[2]
            nx = uy * vz - uz * vy
            ny = uz * vx - ux * vz
            nz = ux * vy - uy * vx
            nl = math.sqrt(nx * nx + ny * ny + nz * nz)
            if nl > 1e-12:
                nx, ny, nz = nx / nl, ny / nl, nz / nl
            else:
                nx, ny, nz = 0.0, 0.0, 0.0
            f.write(
                struct.pack(
                    "<12fH",
                    nx, ny, nz,
                    a[0], a[1], a[2],
                    b[0], b[1], b[2],
                    c[0], c[1], c[2],
                    0,
                )
            )


# ============================================================================
# Part Builders
# ============================================================================
def build_top_plate():
    """Prints face-down at z=0. Includes control cutouts, alignment lip, and 6x M3 bosses."""
    shells = []

    # 1. Main top deck (z = 0..TOP_T)
    outer = rounded_rect(0, 0, BOX_W, BOX_D, CORNER_R)
    holes = []
    # Joystick shaft hole + 4 mounting holes
    holes.append(circle_poly(JOY_CX, JOY_CY, JOY_HOLE_D, segs=40, cw=True))
    for dx in (-JOY_MOUNT_X / 2.0, JOY_MOUNT_X / 2.0):
        for dy in (-JOY_MOUNT_Y / 2.0, JOY_MOUNT_Y / 2.0):
            holes.append(circle_poly(JOY_CX + dx, JOY_CY + dy, JOY_SCREW_D, segs=24, cw=True))
    # 6 Arcade buttons
    for bx, by in BTN_COORDS:
        holes.append(circle_poly(bx, by, BTN_HOLE_D, segs=44, cw=True))
    # Rotary encoder
    holes.append(circle_poly(ENC_CX, ENC_CY, ENC_HOLE_D, segs=28, cw=True))

    deck = extrude_2d(outer, holes, 0.0, TOP_T)
    verify_shell(deck, "top_plate.deck")
    shells.append(deck)

    # 2. Inner alignment lip (z = TOP_T - 0.2 .. TOP_T + 2.0)
    lip_inset = WALL + 0.35
    lip_outer = rounded_rect(lip_inset, lip_inset, BOX_W - 2 * lip_inset, BOX_D - 2 * lip_inset, CORNER_R - lip_inset)
    lip_inner = rounded_rect(lip_inset + 2.0, lip_inset + 2.0, BOX_W - 2 * (lip_inset + 2.0), BOX_D - 2 * (lip_inset + 2.0), CORNER_R - lip_inset - 2.0)
    lip = extrude_2d(lip_outer, [lip_inner], TOP_T - 0.2, TOP_T + 2.0)
    verify_shell(lip, "top_plate.lip")
    shells.append(lip)

    # 3. 6x M3 screw-receiving bosses on underside (z = TOP_T - 0.2 .. TOP_T + 8.0)
    for idx, (sx, sy) in enumerate(SCREW_XY):
        boss = tube_mesh(sx, sy, BOSS_OD, M3_PILOT_D, TOP_T - 0.2, TOP_T + 8.0, segs=32)
        verify_shell(boss, f"top_plate.boss_{idx}")
        shells.append(boss)

    return [tri for sh in shells for tri in sh]


def wall_ring_with_gap(outer_r, inner_r, z0, z1, gap_side=None, gap_x0=0.0, gap_x1=0.0):
    """
    Builds a watertight perimeter wall shell from z0 to z1.
    If gap_side == 'back' (y=0) or 'front' (y=BOX_D), opens a clean slot [gap_x0..gap_x1]
    by tracing a single continuous C-shaped polygon!
    """
    if gap_side is None:
        return extrude_2d(outer_r, [inner_r], z0, z1)

    if gap_side == "back":
        # Open slot along y = 0..WALL for x in [gap_x0, gap_x1]
        # Start at (gap_x1, 0), go CCW around outer to (gap_x0, 0), step in to (gap_x0, WALL),
        # go CW around inner to (gap_x1, WALL), close back to (gap_x1, 0).
        out_pts = []
        # Filter outer vertices in CCW order starting after (gap_x1, 0)
        # rounded_rect starts at bottom-right corner (BOX_W - r, 0)
        out_pts.append((gap_x1, 0.0))
        out_pts.extend(outer_r)
        out_pts.append((gap_x0, 0.0))
        out_pts.append((gap_x0, WALL))
        out_pts.extend(reversed(inner_r))
        out_pts.append((gap_x1, WALL))
        return extrude_2d(out_pts, [], z0, z1)

    if gap_side == "front":
        # Open slot along y = BOX_D - WALL..BOX_D for x in [gap_x0, gap_x1]
        # Split outer_r into vertices after top-edge gap (left half) and before (right half)
        # In rounded_rect: corners 0(BR), 1(TR), 2(TL), 3(BL).
        # Top edge connects end of corner 1 (x=BOX_W-r, y=BOX_D) to start of corner 2 (x=r, y=BOX_D).
        # Find the transition index where y == BOX_D and x drops from > gap_x1 to < gap_x0
        def split_top(poly):
            for i in range(len(poly)):
                p1 = poly[i]
                p2 = poly[(i + 1) % len(poly)]
                if abs(p1[1] - p2[1]) < 1e-4 and p1[1] > BOX_D / 2.0 and p1[0] > p2[0]:
                    return poly[i + 1 :] + poly[: i + 1]
            raise RuntimeError("Top edge not found")

        o_rot = split_top(outer_r)
        i_rot = split_top(inner_r)
        c_poly = [(gap_x0, BOX_D)] + o_rot + [(gap_x1, BOX_D), (gap_x1, BOX_D - WALL)] + list(reversed(i_rot)) + [(gap_x0, BOX_D - WALL)]
        return extrude_2d(c_poly, [], z0, z1)

    raise ValueError(gap_side)


def build_body():
    """Prints bottom-down at z=0. Includes floor, walls w/ USB-C & IR cutouts, 6x M3 pillars, Nano cradle."""
    shells = []

    outer = rounded_rect(0, 0, BOX_W, BOX_D, CORNER_R)
    inner = rounded_rect(WALL, WALL, BOX_W - 2 * WALL, BOX_D - 2 * WALL, CORNER_R - WALL)

    # 1. Floor (z = 0..FLOOR_T) with 6x M3 counterbore holes
    floor_holes = [circle_poly(sx, sy, M3_CBORE_D, segs=28, cw=True) for sx, sy in SCREW_XY]
    floor = extrude_2d(outer, floor_holes, 0.0, FLOOR_T)
    verify_shell(floor, "body.floor")
    shells.append(floor)

    # 2. Walls stacked in clean Z-bands with USB-C slot (back) and IR LED window (front)
    usbc_z0 = USBC_Z - USBC_H / 2.0   # 9.5 mm
    usbc_z1 = USBC_Z + USBC_H / 2.0   # 18.5 mm
    ir_z0 = IR_Z - IR_WIN / 2.0       # 31.2 mm
    ir_z1 = IR_Z + IR_WIN / 2.0       # 36.8 mm

    bands = [
        ("wall_band_0", FLOOR_T - 0.1, usbc_z0 + 0.05, None, 0.0, 0.0),
        ("wall_usbc",   usbc_z0,       usbc_z1,        "back", NANO_CX - USBC_W / 2.0, NANO_CX + USBC_W / 2.0),
        ("wall_band_1", usbc_z1 - 0.05, ir_z0 + 0.05,  None, 0.0, 0.0),
        ("wall_ir",     ir_z0,         ir_z1,          "front", IR_X - IR_WIN / 2.0, IR_X + IR_WIN / 2.0),
        ("wall_band_2", ir_z1 - 0.05,  BODY_H,         None, 0.0, 0.0),
    ]
    for name, z0, z1, side, gx0, gx1 in bands:
        w = wall_ring_with_gap(outer, inner, z0, z1, side, gx0, gx1)
        verify_shell(w, f"body.{name}")
        shells.append(w)

    # 3. 6x Internal M3 screw pillars (counterbore tunnel + 6 mm top flange for M3x12 screws)
    pillar_h = BODY_H - 8.2  # 43.8 mm (meets underside of 8 mm top-plate boss with 0.2 mm gap)
    flange_z0 = pillar_h - 6.0  # 37.8 mm
    for idx, (sx, sy) in enumerate(SCREW_XY):
        lower = tube_mesh(sx, sy, BOSS_OD + 2.0, M3_CBORE_D, 0.0, flange_z0 + 0.1, segs=32)
        upper = tube_mesh(sx, sy, BOSS_OD + 2.0, M3_CLEAR_D, flange_z0, pillar_h, segs=32)
        verify_shell(lower, f"body.pillar_low_{idx}")
        verify_shell(upper, f"body.pillar_up_{idx}")
        shells.append(lower)
        shells.append(upper)

    # 4. Arduino Nano ESP32 Cradle (aligned to rear USB-C port at y=WALL)
    rail_w = 2.5
    for side in (-1, 1):
        # Outer guide wall
        gx = NANO_CX + side * (NANO_W / 2.0 + rail_w / 2.0) - rail_w / 2.0
        guide = box_mesh(gx, WALL - 0.2, FLOOR_T - 0.2, rail_w, NANO_L + 2.2, NANO_RAIL_H + 3.7)
        verify_shell(guide, f"body.nano_guide_{side}")
        shells.append(guide)
        # Inner PCB support ledge
        lx = NANO_CX + side * (NANO_W / 2.0 - 1.2) - 1.2
        ledge = box_mesh(lx, WALL - 0.2, FLOOR_T - 0.2, 2.4, NANO_L + 0.2, NANO_RAIL_H + 0.2)
        verify_shell(ledge, f"body.nano_ledge_{side}")
        shells.append(ledge)

    # Rear stop wall behind Nano PCB
    stop = box_mesh(NANO_CX - NANO_W / 2.0 - rail_w, WALL + NANO_L, FLOOR_T - 0.2, NANO_W + 2 * rail_w, 2.5, NANO_RAIL_H + 3.7)
    verify_shell(stop, "body.nano_stop")
    shells.append(stop)

    return [tri for sh in shells for tri in sh]


def build_nano_clip():
    """U-shaped clip that snaps over the Nano ESP32 cradle rails."""
    clip_w = NANO_W + 9.0  # 27.6 mm
    clip_d = 12.0
    clip_h = 8.0
    leg_w = 2.2
    top_bar = 2.5

    # Build as a single U-shaped extrusion in Y (easier: 3 overlapping boxes or 1 profile)
    shells = [
        box_mesh(0.0, 0.0, 0.0, leg_w, clip_d, clip_h),
        box_mesh(clip_w - leg_w, 0.0, 0.0, leg_w, clip_d, clip_h),
        box_mesh(0.0, 0.0, clip_h - top_bar, clip_w, clip_d, top_bar),
    ]
    for i, sh in enumerate(shells):
        verify_shell(sh, f"nano_clip.{i}")
    return [tri for sh in shells for tri in sh]


def main():
    parts = [
        ("joymote_top_plate.stl", build_top_plate),
        ("joymote_body.stl", build_body),
        ("joymote_nano_clip.stl", build_nano_clip),
    ]
    for filename, builder in parts:
        tris = builder()
        out_path = os.path.join(OUT_DIR, filename)
        write_binary_stl(out_path, tris)
        size_kb = os.path.getsize(out_path) / 1024.0
        print(f"Generated {filename:24s} | {len(tris):6d} tris | {size_kb:6.1f} KB | watertight OK")


if __name__ == "__main__":
    main()
