# JoyMote — Dual-TV Arcade Controller (Arduino Nano ESP32)

Control both a **Samsung Smart TV** (**QN65Q72DDFXZA** / Tizen OS) and an **Insignia Fire TV** using a **Hikig arcade joystick & 6 buttons** (plus optional **rotary encoder**) via **Bluetooth BLE HID (Keyboard + Consumer Control) + 38 kHz IR Blaster**.

Two lit right-column buttons switch between TVs (`JoyMote-Samsung` and `JoyMote-Insignia`), each with its own BLE MAC address and pairing saved in flash. Holding either TV button for **2 seconds** fires that TV's IR Power code and switches to it.

---

## 1. Arduino Nano ESP32 (`ABX00083`) Wiring Map

![JoyMote Wiring Diagram](wiring-diagram.svg)

> [!NOTE]
> `wiring-diagram.svg` reflects the original single-TV layout. Use the table below for the current dual-TV pinout (moves `BTN 3` / `BTN 6` LED power off `VBUS` onto `A4` / `A5` and frees `A0`).

Every pin below uses the **silkscreen label** printed directly on the Arduino Nano ESP32. (`D0/RX`, `D1/TX`, `A0`, `A2`, and `A7` stay free for future add-ons.)

| Component | Wire / Function | Nano Pin | ESP32-S3 GPIO | Samsung Mode | Insignia Fire TV Mode |
| :--- | :--- | :---: | :---: | :--- | :--- |
| **IR Blaster** | To 1 kΩ → NPN Base | `D2` | `GPIO 5` | IR TX (`Samsung32`) | IR TX (`NEC`) |
| **Joystick** | Up | `D3` | `GPIO 6` | Up (BLE) | Up (BLE) |
| **Joystick** | Down | `D4` | `GPIO 7` | Down (BLE) | Down (BLE) |
| **Joystick** | Left | `D5` | `GPIO 8` | Left (BLE) | Left (BLE) |
| **Joystick** | Right | `D6` | `GPIO 9` | Right (BLE) | Right (BLE) |
| **Button 1** *(top-left)* | Signal | `D7` | `GPIO 10` | Tap: OK / Enter (BLE) · Hold: Pause (IR) | Tap: OK / Enter (BLE) · Hold: Play/Pause (BLE) |
| **Button 2** *(top-mid)* | Signal | `D8` | `GPIO 17` | Volume Up (IR, repeat) | Volume Up (BLE Consumer, IR fallback) |
| **Button 3** *(top-right)* | Signal | `D9` | `GPIO 18` | 2s Hold: Samsung Power (IR) | Tap: Switch to Samsung · 2s Hold: Power (IR) |
| **Button 4** *(bot-left)* | Signal | `D10` | `GPIO 21` | Tap: Back / Esc (BLE) · Hold: Home (IR) | Tap: AC Back (BLE) · Hold: AC Home (BLE) |
| **Button 5** *(bot-mid)* | Signal | `D11` | `GPIO 38` | Volume Down (IR, repeat) | Volume Down (BLE Consumer, IR fallback) |
| **Button 6** *(bot-right)* | Signal | `D12` | `GPIO 47` | Tap: Switch to Insignia · 2s Hold: Power (IR) | 2s Hold: Insignia Power (IR) |
| **BTN 3 LED** | `+LED` (3.3V) | `A4` | `GPIO 11` | **Lit** (blinks 2× on Power IR) | Off |
| **BTN 6 LED** | `+LED` (3.3V) | `A5` | `GPIO 12` | Off | **Lit** (blinks 2× on Power IR) |
| **Encoder** *(opt)* | CLK (A) | `A1` | `GPIO 2` | Vol Up/Down (IR) | Vol Up/Down (BLE/IR) |
| **Encoder** *(opt)* | DT (B) | `A3` | `GPIO 4` | Vol Up/Down (IR) | Vol Up/Down (BLE/IR) |
| **Encoder** *(opt)* | Push Click (SW) | `A6` | `GPIO 13` | Mute (IR) | Mute (BLE/IR) |
| **Status LED** | Onboard Yellow LED | `D13` | `GPIO 48` | Slow blink = advertising, solid = paired | Same |

### 2×3 Arcade Button Layout

```text
[ BTN 1: OK (hold Play/Pause) ]   [ BTN 2: Vol Up   ]   [ BTN 3: SAMSUNG (LED, 2s Power)  ]
[ BTN 4: Back (hold Home)     ]   [ BTN 5: Vol Down ]   [ BTN 6: INSIGNIA (LED, 2s Power) ]
```

---

## 2. Converting Your Hikig Arcade Kit (`B07JFXQSM5`)

Your Hikig kit uses **5-pin joysticks** and **3-pin LED buttons**. You don't need the USB encoder boards—and you don't have to cut any wires if you push **male-to-female DuPont jumper wires** into the white JST plugs.

> [!WARNING]
> **Keep 5V off Nano ESP32 GPIO pins!** The Nano ESP32's GPIOs are **3.3V max**. Never connect a `VBUS` 5V wire to `A4`, `A5`, or any other GPIO pin.

* **5-Pin Joystick:** Check the 5-pin socket on the USB encoder PCB to see which end pin is `GND`. Connect `GND` → Nano `GND`, and the other 4 wires → `D3`, `D4`, `D5`, `D6`. (Swap wires if directions are reversed.)
* **3-Pin LED Buttons:** Check the labels next to the 3-pin button sockets on the USB encoder PCB (typically `K1`/`S`, `GND`/`-`, `+5V`/`+`):
  * **Signal (`K1` / `S`)** → Nano GPIO (`D7`–`D12`)
  * **Ground (`GND` / `-`)** → Nano `GND` (tie all grounds together)
  * **LED Power (`+5V` / `+`) on BTN 3 & BTN 6 (TV Mode Indicators):**
    * Disconnect these two `+LED` wires from `VBUS` and connect **BTN 3 `+LED` → `A4`** (Samsung) and **BTN 6 `+LED` → `A5`** (Insignia).
    * **3.3V brightness tip:** Red, yellow, and amber Hikig button LEDs light cleanly off 3.3V GPIOs. Blue, white, or green LEDs have a higher forward voltage (~2.8–3.2V) and may appear dimmer at 3.3V—test them on the Nano's `3V3` pin first, or put red/yellow buttons in the two right-hand slots.
  * **LED Power (`+5V` / `+`) on BTN 1, 2, 4, 5:** Leave disconnected so the active TV button stands out, or connect to `VBUS` if you want them always lit when USB-powered.

---

## 3. IR Blaster Circuit (Power, Volume, Mute & Samsung Home/Pause)

```text
Nano Pin D2 (GPIO 5) ──[ 1 kΩ resistor ]── Base (B) of 2N2222 / 2N3904
                                               │
Nano VBUS (5V) ──[ 68–100 Ω ]──(+) IR LED (-)── Collector (C)
                                               │
                                           Emitter (E) ── GND
```
*(Note: `VBUS` supplies 5V only when powered via USB-C. If you power the board via `VIN` instead, power the IR LED resistor from a 5V rail or use `3.3V` with a `33–47 Ω` resistor.)*

---

## 4. Arduino IDE Setup, Flashing & Dual-TV Pairing

1. **Install Board Support:**
   - Open *Tools → Board → Boards Manager* and install **Arduino ESP32 Boards** by Arduino.
2. **Select Your Board:**
   - *Tools → Board → Arduino ESP32 Boards → **Arduino Nano ESP32***
   - Keep *Tools → Pin Numbering* on **`By Arduino pin (default)`** (the symbolic pin names in [config.h](file:///Users/nathannorton/projects/joymote/joymote/config.h) also work in legacy GPIO mode).
3. **Install Library** (*Tools → Manage Libraries*):
   - **IRremoteESP8266** by David Conran / Sebastien Warin
   - *(Bluetooth BLE HID and NVS `Preferences` are built into the ESP32 core—no extra libraries needed.)*
4. **Optional Insignia Config Flags** in [config.h](file:///Users/nathannorton/projects/joymote/joymote/config.h):
   - `INSIGNIA_VOLUME_OVER_IR`: Leave `0` to send Insignia Volume/Mute over BLE Consumer Control (with NEC IR fallback when disconnected). Set to `1` to force NEC IR directly.
   - `INSIGNIA_SEND_ALT_POWER_IR`: Defaults to `1`, sending both classic Insignia NEC (`0x61A0F00F`) and Toshiba/Fire TV NEC (`0x02FD48B7`) on a 2-second Insignia Power hold so either OEM board responds.
5. **Upload:**
   - Open [joymote.ino](file:///Users/nathannorton/projects/joymote/joymote/joymote.ino) and click **Upload**.
6. **Pair Both TVs:**
   - **Samsung Smart TV (`JoyMote-Samsung`):** Make sure `BTN 3` is lit, then go to *Settings → Connection → External Device Manager → Input Device Manager → Bluetooth Device List* and select **`JoyMote-Samsung`**.
   - **Insignia Fire TV (`JoyMote-Insignia`):** Tap `BTN 6` (it lights up and soft-reboots in ~1 second with its own BLE MAC), then go to *Settings → Controllers & Bluetooth Devices → Other Bluetooth Devices → Add Bluetooth Devices* and select **`JoyMote-Insignia`**.
   - Once connected to the active TV, the Nano's onboard yellow LED (`D13`) turns solid. Switching TVs saves the active profile to flash so JoyMote remembers the last TV after a power cycle.

---

## 5. 3D-Printable Arcade Enclosure

Ready-to-slice `.stl` files and parametric CAD sources live in `enclosure/` (**216 × 136 × 56 mm** — fits standard 220×220+ mm print beds with **no supports**):

* **[joymote_top_plate.stl](file:///Users/nathannorton/projects/joymote/enclosure/joymote_top_plate.stl)** — Top control deck (prints face-down for a smooth bed texture). Cutouts for the Hikig 5-pin joystick (`24.5 mm` shaft + `84×40 mm` M4 mount), 6× arcade buttons (`28.5 mm` holes), upper-right rotary encoder (`7.3 mm`), inner alignment lip, and 6× underside M3 bosses.
* **[joymote_body.stl](file:///Users/nathannorton/projects/joymote/enclosure/joymote_body.stl)** — Lower enclosure shell (prints bottom-down). Includes a front `5.6 mm` IR LED window, rear `14×9 mm` USB-C cutout, internal Arduino Nano ESP32 cradle, and 6× counterbored bottom-up M3 screw tunnels.
* **[joymote_nano_clip.stl](file:///Users/nathannorton/projects/joymote/enclosure/joymote_nano_clip.stl)** — Small U-shaped retainer clip that snaps over the Nano ESP32 cradle rails.
* **Customizing dimensions:** Edit [joymote_enclosure.scad](file:///Users/nathannorton/projects/joymote/enclosure/joymote_enclosure.scad) (OpenSCAD) or [generate_stls.py](file:///Users/nathannorton/projects/joymote/enclosure/generate_stls.py) (e.g., change `BTN_HOLE_D` from `28.5` to `30.2` if your button batch is 30 mm) and re-run `python3 enclosure/generate_stls.py`.

### Print Settings & Fasteners
* **Material:** PLA or PETG
* **Layer height / Walls / Infill:** `0.2 mm`, `3–4` perimeters, `15–20%` gyroid infill, **no supports needed**
* **Hardware:**
  * **6× M3×12 mm** socket-head screws (drop into the bottom counterbores and self-tap into the top plate bosses)
  * **4× M4×12 mm** bolts + nuts (or the screws included with your Hikig joystick)
