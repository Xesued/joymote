#pragma once

// ============================================================================
// 1. Bluetooth BLE HID Settings
//    Each TV profile uses its own BLE name & MAC address so both TVs stay
//    paired cleanly without bonding conflicts.
// ============================================================================
#define BLE_NAME_SAMSUNG  "JoyMote-Samsung"
#define BLE_NAME_INSIGNIA "JoyMote-Insignia"

// ============================================================================
// 2. Optional Hardware & IR Behavior Flags
// ============================================================================
#define ENABLE_ENCODER             0  // Set to 1 if optional rotary encoder is wired
#define INSIGNIA_VOLUME_OVER_IR    0  // Set to 1 to force Insignia NEC IR for Volume/Mute instead of BLE
#define INSIGNIA_SEND_ALT_POWER_IR 1  // Send both classic Insignia NEC (0x61A0F00F) and Toshiba/Fire TV NEC (0x02FD48B7)

// ============================================================================
// 3. Arduino Nano ESP32 (ABX00083) Pin Mapping
//    Uses symbolic Nano labels (D2–D12, A1–A6) so code works in either
//    Arduino IDE "By Arduino pin (default)" or "By GPIO number" mode.
//    (D0/RX, D1/TX, A0, A2/strapping, and A7 remain free!)
// ============================================================================
#define PIN_STATUS_LED   LED_BUILTIN // Silkscreen: D13 / GPIO 48 (Onboard yellow LED)
#define PIN_IR_LED       D2          // Silkscreen: D2  / GPIO 5  (-> 1k resistor -> NPN transistor base)

// 5-Pin Arcade Joystick (Common GND -> Nano GND)
#define PIN_JOY_UP       D3          // Silkscreen: D3  / GPIO 6
#define PIN_JOY_DOWN     D4          // Silkscreen: D4  / GPIO 7
#define PIN_JOY_LEFT     D5          // Silkscreen: D5  / GPIO 8
#define PIN_JOY_RIGHT    D6          // Silkscreen: D6  / GPIO 9

// 6 Arcade Buttons (2x3 Layout: Signal -> Nano pin, GND -> common GND)
//   Top row:    [ BTN 1: OK / hold Play-Pause ]  [ BTN 2: Vol Up   ]  [ BTN 3: Samsung / 2s Power  ]
//   Bottom row: [ BTN 4: Back / hold Home     ]  [ BTN 5: Vol Down ]  [ BTN 6: Insignia / 2s Power ]
#define PIN_BTN_1        D7          // Silkscreen: D7  / GPIO 10 (Tap: OK/Enter | Hold: Play/Pause)
#define PIN_BTN_2        D8          // Silkscreen: D8  / GPIO 17 (Volume Up, hold to repeat)
#define PIN_BTN_3        D9          // Silkscreen: D9  / GPIO 18 (Tap: Samsung Mode | 2s Hold: Samsung Power IR)
#define PIN_BTN_4        D10         // Silkscreen: D10 / GPIO 21 (Tap: Back | Hold: Home)
#define PIN_BTN_5        D11         // Silkscreen: D11 / GPIO 38 (Volume Down, hold to repeat)
#define PIN_BTN_6        D12         // Silkscreen: D12 / GPIO 47 (Tap: Insignia Mode | 2s Hold: Insignia Power IR)

// Mode Button LEDs (Active-HIGH 3.3V outputs — disconnect these two +LED wires from VBUS!)
#define PIN_LED_SAMSUNG  A4          // Silkscreen: A4  / GPIO 11 (BTN 3 +LED)
#define PIN_LED_INSIGNIA A5          // Silkscreen: A5  / GPIO 12 (BTN 6 +LED)

// Optional Rotary Encoder (CLK, DT, SW; connect common/GND pins to Nano GND)
#define PIN_ENC_A        A1          // Silkscreen: A1  / GPIO 2  (Encoder CLK)
#define PIN_ENC_B        A3          // Silkscreen: A3  / GPIO 4  (Encoder DT — skips A2 strapping pin)
#define PIN_ENC_SW       A6          // Silkscreen: A6  / GPIO 13 (Encoder Push Button = Mute)

// ============================================================================
// 4. Timing & Feel
// ============================================================================
#define DEBOUNCE_MS           35    // Switch debounce time
#define HOLD_DELAY_MS         400   // Delay before holding joystick/volume starts repeating
#define REPEAT_RATE_MS        120   // Repeat interval while held
#define HOLD_ACTION_MS        800   // Long-press threshold for BTN 1 (Play/Pause) & BTN 4 (Home)
#define POWER_HOLD_MS         2000  // 2-second hold on BTN 3 / BTN 6 to fire Power IR
#define ENCODER_STEPS_PER_DET 4     // Standard KY-040 / EC11 = 4 (change to 2 if half-step)
