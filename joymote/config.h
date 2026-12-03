#pragma once

// ============================================================================
// 1. Bluetooth BLE HID Settings
// ============================================================================
#define BLE_DEVICE_NAME "JoyMote"

// ============================================================================
// 2. Optional Hardware Features (set to 1 once wired up)
// ============================================================================
#define ENABLE_MODE_SWITCH 0  // Toggle switch between Mode A (TV Nav) & Mode B (Media/IR)
#define ENABLE_ENCODER     0  // Rotary encoder for Volume Up/Down + Mute click

// ============================================================================
// 3. Arduino Nano ESP32 (ABX00083) Pin Mapping
//    Uses symbolic Nano labels (D2–D12, A0–A6) so code works in either
//    Arduino IDE "By Arduino pin (default)" or "By GPIO number" mode.
//    (D0/RX, D1/TX, A2/strapping, A4/SDA, and A5/SCL remain free!)
// ============================================================================
#define PIN_STATUS_LED LED_BUILTIN // Silkscreen: D13 / GPIO 48 (Onboard yellow LED)
#define PIN_IR_LED     D2          // Silkscreen: D2  / GPIO 5  (-> 1k resistor -> NPN transistor base)

// 5-Pin Arcade Joystick (Common GND -> Nano GND)
#define PIN_JOY_UP     D3          // Silkscreen: D3  / GPIO 6
#define PIN_JOY_DOWN   D4          // Silkscreen: D4  / GPIO 7
#define PIN_JOY_LEFT   D5          // Silkscreen: D5  / GPIO 8
#define PIN_JOY_RIGHT  D6          // Silkscreen: D6  / GPIO 9

// 6 Arcade Buttons (Signal pin -> Nano pin, Ground pin -> GND)
#define PIN_BTN_1      D7          // Silkscreen: D7  / GPIO 10 (Mode A: Enter/OK BLE | Mode B: Play IR)
#define PIN_BTN_2      D8          // Silkscreen: D8  / GPIO 17 (Mode A: Back BLE     | Mode B: Rewind IR)
#define PIN_BTN_3      D9          // Silkscreen: D9  / GPIO 18 (Mode A: Home IR      | Mode B: Fast-Forward IR)
#define PIN_BTN_4      D10         // Silkscreen: D10 / GPIO 21 (Mode A: Pause IR     | Mode B: Vol Up IR)
#define PIN_BTN_5      D11         // Silkscreen: D11 / GPIO 38 (Mode A: Power IR     | Mode B: Power IR)
#define PIN_BTN_6      D12         // Silkscreen: D12 / GPIO 47 (Mode A: Mute IR      | Mode B: Source IR)

// Optional Mode Toggle Switch (connect other side to GND; LOW = Mode B, HIGH = Mode A)
#define PIN_MODE_SW    A0          // Silkscreen: A0  / GPIO 1

// Optional Rotary Encoder (CLK, DT, SW; connect common/GND pins to Nano GND)
#define PIN_ENC_A      A1          // Silkscreen: A1  / GPIO 2  (Encoder CLK)
#define PIN_ENC_B      A3          // Silkscreen: A3  / GPIO 4  (Encoder DT — skips A2 strapping pin)
#define PIN_ENC_SW     A6          // Silkscreen: A6  / GPIO 13 (Encoder Push Button — keeps A4/A5 I2C free)

// ============================================================================
// 4. Timing & Feel
// ============================================================================
#define DEBOUNCE_MS           35   // Switch debounce time
#define HOLD_DELAY_MS         400  // Delay before holding joystick starts repeating
#define REPEAT_RATE_MS        120  // Repeat interval while held
#define ENCODER_STEPS_PER_DET 4    // Standard KY-040 / EC11 = 4 (change to 2 if half-step)
