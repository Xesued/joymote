# JoyMote — Samsung TV Arcade Controller (Arduino Nano ESP32)

Control a Samsung Smart TV (**QN65Q72DDFXZA** / Tizen OS) using a **Hikig arcade joystick & 6 buttons** (plus optional **mode toggle switch** and **rotary encoder**) via **Bluetooth BLE HID Keyboard + 38 kHz IR Blaster**.

---

## 1. Arduino Nano ESP32 (`ABX00083`) Wiring Map

![JoyMote Wiring Diagram](wiring-diagram.svg)

Every pin below uses the **silkscreen label** printed directly on the Arduino Nano ESP32. (`D0/RX`, `D1/TX`, `A2`, `A4/SDA`, and `A5/SCL` stay free for future add-ons.)

| Component | Wire / Function | Nano Pin | ESP32-S3 GPIO | Mode A (Default) | Mode B (Switch Closed) |
| :--- | :--- | :---: | :---: | :--- | :--- |
| **IR Blaster** | To 1 kΩ → NPN Base | `D2` | `GPIO 5` | IR TX | IR TX |
| **Joystick** | Up | `D3` | `GPIO 6` | Up (BLE) | Up (BLE) |
| **Joystick** | Down | `D4` | `GPIO 7` | Down (BLE) | Down (BLE) |
| **Joystick** | Left | `D5` | `GPIO 8` | Left (BLE) | Left (BLE) |
| **Joystick** | Right | `D6` | `GPIO 9` | Right (BLE) | Right (BLE) |
| **Button 1** | Signal | `D7` | `GPIO 10` | Enter / OK (BLE) | Play (IR) |
| **Button 2** | Signal | `D8` | `GPIO 17` | Back / Esc (BLE) | Rewind (IR) |
| **Button 3** | Signal | `D9` | `GPIO 18` | Home (IR) | Fast-Forward (IR) |
| **Button 4** | Signal | `D10` | `GPIO 21` | Pause (IR) | Volume Up (IR) |
| **Button 5** | Signal | `D11` | `GPIO 38` | Power (IR) | Power (IR) |
| **Button 6** | Signal | `D12` | `GPIO 47` | Mute (IR) | Source / Input (IR) |
| **Mode Switch** *(opt)* | Toggle to GND | `A0` | `GPIO 1` | Open = Mode A | Closed = Mode B |
| **Encoder** *(opt)* | CLK (A) | `A1` | `GPIO 2` | Vol Up/Down (IR) | FF / Rewind (IR) |
| **Encoder** *(opt)* | DT (B) | `A3` | `GPIO 4` | Vol Up/Down (IR) | FF / Rewind (IR) |
| **Encoder** *(opt)* | Push Click (SW) | `A6` | `GPIO 13` | Mute (IR) | Play (IR) |
| **Status LED** | Onboard Yellow LED | `D13` | `GPIO 48` | Slow blink = advertising, solid = paired | — |

---

## 2. Converting Your Hikig Arcade Kit (`B07JFXQSM5`)

Your Hikig kit uses **5-pin joysticks** and **3-pin LED buttons**. You don't need the USB encoder boards—and you don't have to cut any wires if you push **male-to-female DuPont jumper wires** into the white JST plugs.

> [!WARNING]
> **Keep 5V off Nano ESP32 GPIO pins!** The button LEDs use **5V**, while the Nano ESP32's GPIOs are **3.3V max**. Never connect the `+5V` LED wire to a GPIO pin—only connect it to the Nano's **`VBUS`** (5V when USB-C powered) pin.

* **5-Pin Joystick:** Check the 5-pin socket on the USB encoder PCB to see which end pin is `GND`. Connect `GND` → Nano `GND`, and the other 4 wires → `D3`, `D4`, `D5`, `D6`. (Swap wires if directions are reversed.)
* **3-Pin LED Buttons:** Check the labels next to the 3-pin button sockets on the USB encoder PCB (typically `K1`/`S`, `GND`/`-`, `+5V`/`+`):
  * **Signal (`K1` / `S`)** → Nano GPIO (`D7`, `D8`, `D9`, `D10`, `D11`, `D12`)
  * **Ground (`GND` / `-`)** → Nano `GND` (tie all grounds together)
  * **LED Power (`+5V` / `+`)** → **Optional:** connect to Nano **`VBUS`** pin to light up the buttons when USB-powered, or leave disconnected.

---

## 3. IR Blaster Circuit (Power, Home, Volume, Mute & Media)

```text
Nano Pin D2 (GPIO 5) ──[ 1 kΩ resistor ]── Base (B) of 2N2222 / 2N3904
                                               │
Nano VBUS (5V) ──[ 68–100 Ω ]──(+) IR LED (-)── Collector (C)
                                               │
                                           Emitter (E) ── GND
```
*(Note: `VBUS` supplies 5V only when powered via USB-C. If you power the board via `VIN` instead, power the IR LED resistor from a 5V rail or use `3.3V` with a `33–47 Ω` resistor.)*

---

## 4. Arduino IDE Setup & Flashing

1. **Install Board Support:**
   - Open *Tools → Board → Boards Manager* and install **Arduino ESP32 Boards** by Arduino.
2. **Select Your Board:**
   - *Tools → Board → Arduino ESP32 Boards → **Arduino Nano ESP32***
   - Keep *Tools → Pin Numbering* on **`By Arduino pin (default)`** (the symbolic pin names in [config.h](file:///Users/nathannorton/projects/joymote/joymote/config.h) also work in legacy GPIO mode).
3. **Install Library** (*Tools → Manage Libraries*):
   - **IRremoteESP8266** by David Conran / Sebastien Warin
   - *(Bluetooth BLE HID uses the built-in ESP32 `BLEHIDDevice` library—no extra BLE library needed.)*
4. **Upload:**
   - Open [joymote.ino](file:///Users/nathannorton/projects/joymote/joymote/joymote.ino) and click **Upload**.
5. **Pair with Your Samsung TV:**
   - On your TV, go to *Settings → Connection → External Device Manager → Input Device Manager → Bluetooth Device List*.
   - Select **JoyMote** to pair. Once connected, the Nano's onboard yellow LED (`D13`) will turn solid.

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

