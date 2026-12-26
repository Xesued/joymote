// ============================================================================
// JoyMote — 3D-Printable Arcade TV Remote Enclosure (Arduino Nano ESP32)
// ============================================================================
// Fits standard 220x220+ mm print beds (214 x 136 x 56 mm overall).
// Prints in 3 support-free pieces, fastened bottom-up with 6x M3x12 screws.
//
// How to export individual STLs in OpenSCAD:
//   Set `part` below to "top_plate", "body", or "nano_clip", then F6 -> Export STL.
// ============================================================================

part = "all"; // "all" | "top_plate" | "body" | "nano_clip"

$fn = 64;

// ---- Overall Enclosure Dimensions (mm) ----
box_w       = 216;   // X width (fits 220x220+ mm beds)
box_d       = 136;   // Y depth
box_h       = 56;    // Total assembled height (body + top plate)
corner_r    = 10;    // Outer corner radius
wall        = 3.5;   // Side wall thickness
floor_t     = 3.5;   // Bottom floor thickness
top_t       = 4.0;   // Top plate thickness (rigid, fits snap-in/screw-in buttons)
body_h      = box_h - top_t; // 52 mm

// ---- Hikig Arcade Hardware Dimensions (adjust if your batch differs) ----
btn_hole_d  = 28.5;  // 28.5 mm for 28mm Hikig LED buttons (change to 30.2 if 30mm)
joy_hole_d  = 24.5;  // Joystick shaft clearance hole
joy_cx      = 54;    // Joystick center X (95mm plate spans 6.5..101.5 mm)
joy_cy      = 66;    // Joystick center Y (60mm plate spans 36..96 mm)
joy_mount_x = 84;    // Joystick plate screw spacing X (Sanwa/Hikig standard)
joy_mount_y = 40;    // Joystick plate screw spacing Y
joy_screw_d = 4.4;   // M4 clearance holes

// 6 Arcade Buttons (ergonomic slight-arc 2x3 layout, clear of joystick plate)
btn_coords = [
  [122, 84], // BTN 1 (OK / hold Play-Pause)
  [156, 90], // BTN 2 (Volume Up)
  [190, 86], // BTN 3 (Samsung Mode LED / 2s Power)
  [119, 48], // BTN 4 (Back / hold Home)
  [153, 54], // BTN 5 (Volume Down)
  [187, 50]  // BTN 6 (Insignia Mode LED / 2s Power)
];

// Rotary Encoder (EC11 / KY-040) — upper-right volume knob
enc_cx      = 192;
enc_cy      = 117;
enc_hole_d  = 7.3;   // M7 threaded shaft

// Front IR LED Window (Y = box_d, aimed at TV)
ir_x        = box_w / 2;
ir_z        = 34;
ir_hole_d   = 5.4;   // 5 mm IR LED snug fit

// Rear USB-C Cutout (Y = 0) & Arduino Nano ESP32 Cradle (45 x 18 mm PCB)
nano_w      = 18.6;  // 18 mm PCB + 0.6 mm clearance
nano_l      = 45.6;  // 45 mm PCB + 0.6 mm clearance
nano_cx     = box_w / 2;
nano_rail_h = 8.0;   // Clearance underneath for solder joints/pins
usbc_w      = 14.0;
usbc_h      = 9.0;
usbc_z      = floor_t + nano_rail_h + 2.5;

// ---- 6x Bottom-Up M3x12 Screw Bosses ----
screw_xy = [
  [11, 11],
  [box_w / 2, 11],
  [box_w - 11, 11],
  [11, box_d - 11],
  [box_w / 2, box_d - 11],
  [box_w - 11, box_d - 11]
];
boss_od     = 9.0;
m3_pilot_d  = 2.8;   // Self-tapping M3 into PLA/PETG (top plate bosses)
m3_clear_d  = 3.4;   // M3 clearance hole (body pillars)
m3_cbore_d  = 6.4;   // M3 socket-head clearance tunnel from bottom
pillar_flange_z = body_h - 6.0; // M3x12 screw goes through 6mm flange + 6mm into lid

// ---- Helper: 2D Rounded Rectangle ----
module rrect(w, d, r) {
  hull() {
    translate([r, r])         circle(r = r);
    translate([w - r, r])     circle(r = r);
    translate([r, d - r])     circle(r = r);
    translate([w - r, d - r]) circle(r = r);
  }
}

// ============================================================================
// PART 1: TOP CONTROL PLATE (prints face-down for smooth finish, no supports)
// ============================================================================
module top_plate() {
  difference() {
    union() {
      // Main top deck
      linear_extrude(height = top_t)
        rrect(box_w, box_d, corner_r);

      // Inner alignment lip (2 mm tall, inset by wall + 0.3 mm clearance)
      translate([0, 0, top_t])
        linear_extrude(height = 2.0)
          difference() {
            offset(r = -(wall + 0.35)) rrect(box_w, box_d, corner_r);
            offset(r = -(wall + 2.35)) rrect(box_w, box_d, corner_r);
          }

      // 6x Underside M3 screw-receiving bosses (8 mm tall)
      for (p = screw_xy) {
        translate([p[0], p[1], top_t])
          cylinder(d = boss_od, h = 8.0);
      }
    }

    // Joystick center shaft hole
    translate([joy_cx, joy_cy, -1])
      cylinder(d = joy_hole_d, h = top_t + 10);

    // Joystick 4x mounting holes
    for (dx = [-joy_mount_x / 2, joy_mount_x / 2])
      for (dy = [-joy_mount_y / 2, joy_mount_y / 2])
        translate([joy_cx + dx, joy_cy + dy, -1])
          cylinder(d = joy_screw_d, h = top_t + 10);

    // 6x Arcade button holes
    for (b = btn_coords)
      translate([b[0], b[1], -1])
        cylinder(d = btn_hole_d, h = top_t + 10);

    // Rotary encoder hole
    translate([enc_cx, enc_cy, -1])
      cylinder(d = enc_hole_d, h = top_t + 10);

    // 6x M3 pilot holes in bosses (blind holes, stop 1.5 mm from top face)
    for (p = screw_xy)
      translate([p[0], p[1], 1.5])
        cylinder(d = m3_pilot_d, h = top_t + 9.0);
  }
}

// ============================================================================
// PART 2: MAIN LOWER BODY (prints bottom-down, no supports)
// ============================================================================
module body() {
  difference() {
    union() {
      // Outer shell
      linear_extrude(height = body_h)
        rrect(box_w, box_d, corner_r);
    }

    // Hollow interior cavity
    translate([0, 0, floor_t])
      linear_extrude(height = body_h)
        offset(r = -wall) rrect(box_w, box_d, corner_r);

    // Front IR LED hole (Y = box_d)
    translate([ir_x, box_d + 1, ir_z])
      rotate([90, 0, 0])
        cylinder(d = ir_hole_d, h = wall + 4);

    // Rear USB-C cutout (Y = 0)
    translate([nano_cx - usbc_w / 2, -1, usbc_z - usbc_h / 2])
      cube([usbc_w, wall + 4, usbc_h]);
  }

  // 6x Internal M3 screw pillars with bottom counterbore tunnels
  for (p = screw_xy) {
    difference() {
      translate([p[0], p[1], 0])
        cylinder(d = boss_od + 2.0, h = body_h - 8.2);
      // M3 clearance hole through top flange
      translate([p[0], p[1], -1])
        cylinder(d = m3_clear_d, h = body_h);
      // Counterbore tunnel from bottom up to 6 mm below pillar top
      translate([p[0], p[1], -1])
        cylinder(d = m3_cbore_d, h = body_h - 8.2 - 6.0 + 1);
    }
  }

  // Arduino Nano ESP32 Cradle (aligned with rear USB-C port)
  rail_w = 2.5;
  for (side = [-1, 1]) {
    // Support ledge + outer guide wall
    translate([nano_cx + side * (nano_w / 2 + rail_w / 2) - rail_w / 2, wall, floor_t])
      cube([rail_w, nano_l + 2, nano_rail_h + 3.5]);
    translate([nano_cx + side * (nano_w / 2 - 1.2) - 1.2, wall, floor_t])
      cube([2.4, nano_l, nano_rail_h]);
  }
  // Rear stop wall at far end of Nano PCB
  translate([nano_cx - nano_w / 2 - rail_w, wall + nano_l, floor_t])
    cube([nano_w + 2 * rail_w, 2.5, nano_rail_h + 3.5]);
}

// ============================================================================
// PART 3: NANO ESP32 RETAINER CLIP (snaps over cradle rails)
// ============================================================================
module nano_clip() {
  clip_w = nano_w + 9.0;
  clip_d = 12.0;
  clip_h = 8.0;
  difference() {
    cube([clip_w, clip_d, clip_h]);
    translate([2.2, -1, -1])
      cube([clip_w - 4.4, clip_d + 2, clip_h - 2.5 + 1]);
  }
}

// ---- Render Selector ----
if (part == "top_plate") {
  // Already face-down at z=0 for smooth PEI bed finish (no supports)
  top_plate();
} else if (part == "body") {
  body();
} else if (part == "nano_clip") {
  nano_clip();
} else {
  // Exploded assembly preview
  color("Teal") body();
  color("SlateGray") translate([0, box_d, body_h + 18 + top_t]) rotate([180, 0, 0]) top_plate();
  color("Orange") translate([nano_cx - (nano_w + 9.0) / 2, 22, floor_t + nano_rail_h + 10]) nano_clip();
}
