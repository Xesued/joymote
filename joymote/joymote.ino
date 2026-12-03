/*
 * JoyMote — Arcade Joystick & Button Remote for Samsung Smart TV (QN65Q72DDFXZA)
 * Board: Arduino Nano ESP32 (ABX00083)
 *
 * Hybrid Control (No Wi-Fi required):
 *   - Bluetooth BLE HID Keyboard: Zero-line-of-sight D-pad navigation, Enter/OK, Back
 *   - 38 kHz IR Blaster (IRremoteESP8266): Power, Home, Volume Up/Down, Mute, Source, Media
 *   - Mode Switch (opt): Flips the 6 buttons between Mode A (TV Nav) and Mode B (Media/Extra IR)
 *   - Rotary Encoder (opt): Volume Up/Down (Mode A) or Rewind/Fast-Forward (Mode B), click = Mute/Play
 */

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLEHIDDevice.h>
#include <HIDTypes.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>

#include "config.h"

// Standard USB HID Keyboard Usage IDs (Usage Page 0x07)
constexpr uint8_t HID_KEY_ENTER = 0x28;
constexpr uint8_t HID_KEY_ESC   = 0x29;
constexpr uint8_t HID_KEY_RIGHT = 0x4F;
constexpr uint8_t HID_KEY_LEFT  = 0x50;
constexpr uint8_t HID_KEY_DOWN  = 0x51;
constexpr uint8_t HID_KEY_UP    = 0x52;

// Samsung 32-bit IR Codes (Samsung32 protocol @ 38 kHz)
constexpr uint64_t IR_SAMSUNG_POWER  = 0xE0E040BF;
constexpr uint64_t IR_SAMSUNG_SOURCE = 0xE0E0807F;
constexpr uint64_t IR_SAMSUNG_VOLUP  = 0xE0E0E01F;
constexpr uint64_t IR_SAMSUNG_VOLDN  = 0xE0E0D02F;
constexpr uint64_t IR_SAMSUNG_MUTE   = 0xE0E0F00F;
constexpr uint64_t IR_SAMSUNG_HOME   = 0xE0E09E61; // Smart Hub / Home
constexpr uint64_t IR_SAMSUNG_PLAY   = 0xE0E0E21D;
constexpr uint64_t IR_SAMSUNG_PAUSE  = 0xE0E052AD;
constexpr uint64_t IR_SAMSUNG_REWIND = 0xE0E0A25D;
constexpr uint64_t IR_SAMSUNG_FF     = 0xE0E012ED;

// Standard USB HID Keyboard Report Descriptor (Report ID 1)
static const uint8_t KEYBOARD_REPORT_MAP[] = {
  0x05, 0x01,       // Usage Page (Generic Desktop)
  0x09, 0x06,       // Usage (Keyboard)
  0xA1, 0x01,       // Collection (Application)
    0x85, 0x01,     //   Report ID (1)
    0x05, 0x07,     //   Usage Page (Key Codes)
    0x19, 0xE0,     //   Usage Minimum (Left Control)
    0x29, 0xE7,     //   Usage Maximum (Right GUI)
    0x15, 0x00,     //   Logical Minimum (0)
    0x25, 0x01,     //   Logical Maximum (1)
    0x75, 0x01,     //   Report Size (1)
    0x95, 0x08,     //   Report Count (8)
    0x81, 0x02,     //   Input (Data, Variable, Absolute) - Modifier byte
    0x95, 0x01,     //   Report Count (1)
    0x75, 0x08,     //   Report Size (8)
    0x81, 0x01,     //   Input (Constant) - Reserved byte
    0x95, 0x05,     //   Report Count (5)
    0x75, 0x01,     //   Report Size (1)
    0x05, 0x08,     //   Usage Page (LEDs)
    0x19, 0x01,     //   Usage Minimum (Num Lock)
    0x29, 0x05,     //   Usage Maximum (Kana)
    0x91, 0x02,     //   Output (Data, Variable, Absolute) - LED report
    0x95, 0x01,     //   Report Count (1)
    0x75, 0x03,     //   Report Size (3)
    0x91, 0x01,     //   Output (Constant) - LED padding
    0x95, 0x06,     //   Report Count (6)
    0x75, 0x08,     //   Report Size (8)
    0x15, 0x00,     //   Logical Minimum (0)
    0x25, 0x65,     //   Logical Maximum (101)
    0x05, 0x07,     //   Usage Page (Key Codes)
    0x19, 0x00,     //   Usage Minimum (0)
    0x29, 0x65,     //   Usage Maximum (101)
    0x81, 0x00,     //   Input (Data, Array) - 6-key rollover
  0xC0              // End Collection
};

enum ActionType {
  ACT_NONE,
  ACT_BLE_KEY,
  ACT_IR_CODE
};

struct Action {
  ActionType type;
  uint8_t bleKey;    // USB HID keycode (when ACT_BLE_KEY)
  uint64_t irCode;   // 32-bit Samsung IR code (when ACT_IR_CODE)
};

struct InputMapping {
  uint8_t pin;
  const char* label;
  Action modeA;      // Normal TV Remote mode
  Action modeB;      // Alternate / Media mode
  bool allowRepeat;  // True for directional joystick

  // Runtime debounce & repeat state
  bool lastRawState;
  bool stablePressed;
  unsigned long lastDebounceTime;
  unsigned long pressStartTime;
  unsigned long lastRepeatTime;
};

InputMapping inputs[] = {
  // 5-Pin Joystick (BLE HID arrow keys in both modes, with hold-to-repeat)
  { PIN_JOY_UP,    "JOY_UP",    { ACT_BLE_KEY, HID_KEY_UP,    0 },                { ACT_BLE_KEY, HID_KEY_UP,    0 },                 true,  HIGH, false, 0, 0, 0 },
  { PIN_JOY_DOWN,  "JOY_DOWN",  { ACT_BLE_KEY, HID_KEY_DOWN,  0 },                { ACT_BLE_KEY, HID_KEY_DOWN,  0 },                 true,  HIGH, false, 0, 0, 0 },
  { PIN_JOY_LEFT,  "JOY_LEFT",  { ACT_BLE_KEY, HID_KEY_LEFT,  0 },                { ACT_BLE_KEY, HID_KEY_LEFT,  0 },                 true,  HIGH, false, 0, 0, 0 },
  { PIN_JOY_RIGHT, "JOY_RIGHT", { ACT_BLE_KEY, HID_KEY_RIGHT, 0 },                { ACT_BLE_KEY, HID_KEY_RIGHT, 0 },                 true,  HIGH, false, 0, 0, 0 },

  // 6 Arcade Buttons (Mode A = TV Navigation, Mode B = Media / Extra IR)
  { PIN_BTN_1,     "BTN_1",     { ACT_BLE_KEY, HID_KEY_ENTER, 0 },                { ACT_IR_CODE, 0,             IR_SAMSUNG_PLAY },   false, HIGH, false, 0, 0, 0 },
  { PIN_BTN_2,     "BTN_2",     { ACT_BLE_KEY, HID_KEY_ESC,   0 },                { ACT_IR_CODE, 0,             IR_SAMSUNG_REWIND }, false, HIGH, false, 0, 0, 0 },
  { PIN_BTN_3,     "BTN_3",     { ACT_IR_CODE, 0,             IR_SAMSUNG_HOME },  { ACT_IR_CODE, 0,             IR_SAMSUNG_FF },     false, HIGH, false, 0, 0, 0 },
  { PIN_BTN_4,     "BTN_4",     { ACT_IR_CODE, 0,             IR_SAMSUNG_PAUSE }, { ACT_IR_CODE, 0,             IR_SAMSUNG_VOLUP },  false, HIGH, false, 0, 0, 0 },
  { PIN_BTN_5,     "BTN_5",     { ACT_IR_CODE, 0,             IR_SAMSUNG_POWER }, { ACT_IR_CODE, 0,             IR_SAMSUNG_POWER },  false, HIGH, false, 0, 0, 0 },
  { PIN_BTN_6,     "BTN_6",     { ACT_IR_CODE, 0,             IR_SAMSUNG_MUTE },  { ACT_IR_CODE, 0,             IR_SAMSUNG_SOURCE }, false, HIGH, false, 0, 0, 0 },

#if ENABLE_ENCODER
  // Rotary Encoder Push-Button (Mute in Mode A, Play in Mode B)
  { PIN_ENC_SW,    "ENC_SW",    { ACT_IR_CODE, 0,             IR_SAMSUNG_MUTE },  { ACT_IR_CODE, 0,             IR_SAMSUNG_PLAY },   false, HIGH, false, 0, 0, 0 },
#endif
};

constexpr size_t NUM_INPUTS = sizeof(inputs) / sizeof(inputs[0]);

IRsend irsend(PIN_IR_LED);
BLEHIDDevice* bleHid = nullptr;
BLECharacteristic* inputReport = nullptr;
volatile bool bleConnected = false;

unsigned long ledBlinkUntil = 0;

class JoyMoteBleCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    bleConnected = true;
    Serial.println("[BLE] Connected to TV!");
  }

  void onDisconnect(BLEServer* pServer) override {
    bleConnected = false;
    Serial.println("[BLE] Disconnected — restarting advertising...");
    BLEDevice::startAdvertising();
  }
};

// Rotary encoder ISR state (Gray-code quadrature table)
#if ENABLE_ENCODER
volatile int32_t encoderTicks = 0;
volatile uint8_t lastEncState = 0;

// Lookup table indexed by (prevState << 2) | currState
const int8_t ENC_TABLE[16] = {
   0, -1,  1,  0,
   1,  0,  0, -1,
  -1,  0,  0,  1,
   0,  1, -1,  0
};

void IRAM_ATTR onEncoderISR() {
  uint8_t curr = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  uint8_t idx  = (lastEncState << 2) | curr;
  encoderTicks += ENC_TABLE[idx];
  lastEncState = curr;
}
#endif

bool isModeB() {
#if ENABLE_MODE_SWITCH
  return digitalRead(PIN_MODE_SW) == LOW;
#else
  return false;
#endif
}

void flashStatusLed(unsigned long durationMs = 60) {
  ledBlinkUntil = millis() + durationMs;
}

void initBleHid() {
  BLEDevice::init(BLE_DEVICE_NAME);

  BLEServer* pServer = BLEDevice::createServer();
  pServer->setCallbacks(new JoyMoteBleCallbacks());

  bleHid = new BLEHIDDevice(pServer);
  inputReport = bleHid->inputReport(1); // Report ID 1 (matches KEYBOARD_REPORT_MAP)

  bleHid->manufacturer()->setValue("JoyMote");
  bleHid->pnp(0x02, 0x05AC, 0x820A, 0x0210);
  bleHid->hidInfo(0x00, 0x01);

  BLESecurity* pSecurity = new BLESecurity();
  pSecurity->setAuthenticationMode(ESP_LE_AUTH_BOND);
  pSecurity->setCapability(ESP_IO_CAP_NONE);

  bleHid->reportMap(const_cast<uint8_t*>(KEYBOARD_REPORT_MAP), sizeof(KEYBOARD_REPORT_MAP));
  bleHid->startServices();

  BLEAdvertising* pAdvertising = pServer->getAdvertising();
  pAdvertising->setAppearance(HID_KEYBOARD);
  pAdvertising->addServiceUUID(bleHid->hidService()->getUUID());
  pAdvertising->start();

  bleHid->setBatteryLevel(100);
  Serial.println("[BLE] Advertising as '" BLE_DEVICE_NAME "' — pair in TV Bluetooth Device List.");
}

void sendBleKey(const char* label, uint8_t keycode) {
  if (!bleConnected || inputReport == nullptr) {
    Serial.printf("[BLE] Not paired/connected, skipped %s (0x%02X)\n", label, keycode);
    return;
  }

  uint8_t report[8] = { 0, 0, keycode, 0, 0, 0, 0, 0 };
  inputReport->setValue(report, sizeof(report));
  inputReport->notify();

  delay(25);

  memset(report, 0, sizeof(report));
  inputReport->setValue(report, sizeof(report));
  inputReport->notify();

  Serial.printf("[BLE] %s -> HID 0x%02X\n", label, keycode);
}

void executeAction(const char* label, const Action& act) {
  flashStatusLed();
  switch (act.type) {
    case ACT_BLE_KEY:
      sendBleKey(label, act.bleKey);
      break;
    case ACT_IR_CODE:
      irsend.sendSAMSUNG(act.irCode, 32);
      Serial.printf("[IR] %s -> 0x%llX\n", label, act.irCode);
      break;
    case ACT_NONE:
    default:
      break;
  }
}

void updateStatusLed(unsigned long now) {
  if (now < ledBlinkUntil) {
    // Brief off-pulse when connected, or on-pulse when disconnected
    digitalWrite(PIN_STATUS_LED, bleConnected ? LOW : HIGH);
  } else if (bleConnected) {
    digitalWrite(PIN_STATUS_LED, HIGH);
  } else {
    // Slow blink while advertising / waiting for Bluetooth pairing
    digitalWrite(PIN_STATUS_LED, (now / 500) % 2);
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== JoyMote (Arduino Nano ESP32 — BLE HID + IR) ===");

  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_STATUS_LED, LOW);

  // Init 38 kHz IR blaster
  irsend.begin();

  // Init joystick & button inputs
  for (size_t i = 0; i < NUM_INPUTS; i++) {
    pinMode(inputs[i].pin, INPUT_PULLUP);
  }

#if ENABLE_MODE_SWITCH
  pinMode(PIN_MODE_SW, INPUT_PULLUP);
#endif

#if ENABLE_ENCODER
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  lastEncState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEncoderISR, CHANGE);
#endif

  // Start Bluetooth BLE HID Keyboard
  initBleHid();
}

void loop() {
  unsigned long now = millis();
  updateStatusLed(now);

  bool altMode = isModeB();

  // 1. Poll joystick & arcade buttons
  for (size_t i = 0; i < NUM_INPUTS; i++) {
    InputMapping& inp = inputs[i];
    bool rawState = digitalRead(inp.pin); // LOW when pressed

    if (rawState != inp.lastRawState) {
      inp.lastDebounceTime = now;
      inp.lastRawState = rawState;
    }

    if ((now - inp.lastDebounceTime) > DEBOUNCE_MS) {
      bool isPressed = (rawState == LOW);

      if (isPressed && !inp.stablePressed) {
        inp.stablePressed = true;
        inp.pressStartTime = now;
        inp.lastRepeatTime = now;
        executeAction(inp.label, altMode ? inp.modeB : inp.modeA);
      } else if (isPressed && inp.stablePressed && inp.allowRepeat) {
        if ((now - inp.pressStartTime) >= HOLD_DELAY_MS &&
            (now - inp.lastRepeatTime) >= REPEAT_RATE_MS) {
          inp.lastRepeatTime = now;
          executeAction(inp.label, altMode ? inp.modeB : inp.modeA);
        }
      } else if (!isPressed && inp.stablePressed) {
        inp.stablePressed = false;
      }
    }
  }

  // 2. Process rotary encoder detents (Mode A: Volume IR, Mode B: Rewind/FF IR)
#if ENABLE_ENCODER
  int32_t ticks = 0;
  noInterrupts();
  if (encoderTicks >= ENCODER_STEPS_PER_DET || encoderTicks <= -ENCODER_STEPS_PER_DET) {
    ticks = encoderTicks / ENCODER_STEPS_PER_DET;
    encoderTicks -= ticks * ENCODER_STEPS_PER_DET;
  }
  interrupts();

  while (ticks > 0) {
    if (altMode) {
      executeAction("ENC_CW", { ACT_IR_CODE, 0, IR_SAMSUNG_FF });
    } else {
      executeAction("ENC_CW", { ACT_IR_CODE, 0, IR_SAMSUNG_VOLUP });
    }
    ticks--;
  }
  while (ticks < 0) {
    if (altMode) {
      executeAction("ENC_CCW", { ACT_IR_CODE, 0, IR_SAMSUNG_REWIND });
    } else {
      executeAction("ENC_CCW", { ACT_IR_CODE, 0, IR_SAMSUNG_VOLDN });
    }
    ticks++;
  }
#endif
}
