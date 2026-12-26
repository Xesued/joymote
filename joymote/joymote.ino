/*
 * JoyMote — Dual-TV Arcade Controller (Samsung Smart TV + Insignia Fire TV)
 * Board: Arduino Nano ESP32 (ABX00083)
 *
 * Hybrid Control (No Wi-Fi required):
 *   - Composite Bluetooth BLE HID (Keyboard + Consumer Control) with per-TV
 *     BLE name & MAC address saved in flash (NVS Preferences).
 *   - 38 kHz IR Blaster (IRremoteESP8266):
 *       * Samsung Smart TV: Samsung32 protocol (Power, Vol+, Vol-, Mute, Home, Pause)
 *       * Insignia Fire TV: NEC protocol (Power, optional Toshiba/Fire TV alt Power, Vol/Mute fallback)
 *   - Lit Right-Column TV Mode/Power Buttons:
 *       * BTN 3 (top-right, LED on A4): Tap = Samsung mode | 2s hold = Samsung Power IR
 *       * BTN 6 (bottom-right, LED on A5): Tap = Insignia mode | 2s hold = Insignia Power IR
 *   - Optional Rotary Encoder: Vol Up/Down + Mute click for active TV
 */

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLEHIDDevice.h>
#include <HIDTypes.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <Preferences.h>
#include <esp_system.h>
#if __has_include(<esp_mac.h>)
  #include <esp_mac.h>
#endif

#include "config.h"

enum TvMode : uint8_t {
  TV_SAMSUNG  = 0,
  TV_INSIGNIA = 1
};

// Standard USB HID Keyboard Usage IDs (Usage Page 0x07, Report ID 1)
constexpr uint8_t HID_KEY_ENTER = 0x28;
constexpr uint8_t HID_KEY_ESC   = 0x29;
constexpr uint8_t HID_KEY_RIGHT = 0x4F;
constexpr uint8_t HID_KEY_LEFT  = 0x50;
constexpr uint8_t HID_KEY_DOWN  = 0x51;
constexpr uint8_t HID_KEY_UP    = 0x52;

// Standard USB HID Consumer Control Usage IDs (Usage Page 0x0C, Report ID 2)
constexpr uint16_t HID_CONS_PLAY_PAUSE = 0x00CD;
constexpr uint16_t HID_CONS_MUTE       = 0x00E2;
constexpr uint16_t HID_CONS_VOL_UP     = 0x00E9;
constexpr uint16_t HID_CONS_VOL_DOWN   = 0x00EA;
constexpr uint16_t HID_CONS_HOME       = 0x0223; // AC Home
constexpr uint16_t HID_CONS_BACK       = 0x0224; // AC Back

// Samsung 32-bit IR Codes (Samsung32 protocol @ 38 kHz)
constexpr uint64_t IR_SAMSUNG_POWER = 0xE0E040BF;
constexpr uint64_t IR_SAMSUNG_VOLUP = 0xE0E0E01F;
constexpr uint64_t IR_SAMSUNG_VOLDN = 0xE0E0D02F;
constexpr uint64_t IR_SAMSUNG_MUTE  = 0xE0E0F00F;
constexpr uint64_t IR_SAMSUNG_HOME  = 0xE0E09E61; // Smart Hub / Home
constexpr uint64_t IR_SAMSUNG_PAUSE = 0xE0E052AD;

// Insignia Fire TV 32-bit NEC IR Codes (@ 38 kHz)
constexpr uint64_t IR_INSIGNIA_POWER     = 0x61A0F00F;
constexpr uint64_t IR_INSIGNIA_POWER_ALT = 0x02FD48B7; // Toshiba / Fire TV OEM variant
constexpr uint64_t IR_INSIGNIA_VOLUP     = 0x61A030CF;
constexpr uint64_t IR_INSIGNIA_VOLDN     = 0x61A0B04F;
constexpr uint64_t IR_INSIGNIA_MUTE      = 0x61A0708F;

// Composite USB HID Report Descriptor:
//   Report ID 1: Standard Keyboard (8-byte report)
//   Report ID 2: Consumer Control  (2-byte 16-bit usage report)
static const uint8_t HID_REPORT_MAP[] = {
  // ---- Report ID 1: Keyboard ----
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
  0xC0,             // End Collection

  // ---- Report ID 2: Consumer Control (AC Home, AC Back, Vol+/-, Mute, Play/Pause) ----
  0x05, 0x0C,       // Usage Page (Consumer)
  0x09, 0x01,       // Usage (Consumer Control)
  0xA1, 0x01,       // Collection (Application)
    0x85, 0x02,     //   Report ID (2)
    0x15, 0x00,     //   Logical Minimum (0)
    0x26, 0xFF, 0x03, // Logical Maximum (0x03FF = 1023)
    0x19, 0x00,     //   Usage Minimum (0)
    0x2A, 0xFF, 0x03, // Usage Maximum (0x03FF = 1023)
    0x75, 0x10,     //   Report Size (16)
    0x95, 0x01,     //   Report Count (1)
    0x81, 0x00,     //   Input (Data, Array, Absolute)
  0xC0              // End Collection
};

enum ActionType : uint8_t {
  ACT_NONE,
  ACT_BLE_KEY,
  ACT_BLE_CONSUMER,
  ACT_IR_SAMSUNG,
  ACT_IR_NEC,
  ACT_INSIGNIA_VOL_UP,
  ACT_INSIGNIA_VOL_DN,
  ACT_INSIGNIA_MUTE,
  ACT_INSIGNIA_POWER
};

enum InputBehavior : uint8_t {
  BEH_REPEAT,     // Immediate press + hold-to-repeat (joystick, volume buttons)
  BEH_TAP_HOLD,   // Tap on release (< HOLD_ACTION_MS), hold once (>= HOLD_ACTION_MS)
  BEH_TV_SELECT   // Tap switches TV mode; 2s hold fires target TV Power IR & switches
};

struct Action {
  ActionType type;
  uint8_t bleKey;      // USB HID Keyboard usage (ACT_BLE_KEY)
  uint16_t consumer;   // USB HID Consumer usage (ACT_BLE_CONSUMER)
  uint64_t irCode;     // 32-bit IR code (ACT_IR_SAMSUNG / ACT_IR_NEC)
};

constexpr Action makeNone()                     { return { ACT_NONE, 0, 0, 0 }; }
constexpr Action makeBleKey(uint8_t key)        { return { ACT_BLE_KEY, key, 0, 0 }; }
constexpr Action makeConsumer(uint16_t usage)   { return { ACT_BLE_CONSUMER, 0, usage, 0 }; }
constexpr Action makeIrSamsung(uint64_t code)   { return { ACT_IR_SAMSUNG, 0, 0, code }; }
constexpr Action makeIrNec(uint64_t code)       { return { ACT_IR_NEC, 0, 0, code }; }
constexpr Action makeInsigniaVolUp()            { return { ACT_INSIGNIA_VOL_UP, 0, 0, 0 }; }
constexpr Action makeInsigniaVolDn()            { return { ACT_INSIGNIA_VOL_DN, 0, 0, 0 }; }
constexpr Action makeInsigniaMute()             { return { ACT_INSIGNIA_MUTE, 0, 0, 0 }; }
constexpr Action makeInsigniaPower()            { return { ACT_INSIGNIA_POWER, 0, 0, 0 }; }

struct InputMapping {
  uint8_t pin;
  const char* label;
  InputBehavior behavior;
  TvMode targetTv;        // Used by BEH_TV_SELECT
  Action samsungTap;
  Action samsungHold;     // Used by BEH_TAP_HOLD
  Action insigniaTap;
  Action insigniaHold;    // Used by BEH_TAP_HOLD

  // Runtime debounce & press state
  bool lastRawState;
  bool stablePressed;
  bool longPressFired;
  unsigned long lastDebounceTime;
  unsigned long pressStartTime;
  unsigned long lastRepeatTime;
};

InputMapping inputs[] = {
  // 5-Pin Joystick (BLE HID arrow keys on both TVs, immediate + hold-to-repeat)
  { PIN_JOY_UP,    "JOY_UP",    BEH_REPEAT,   TV_SAMSUNG,  makeBleKey(HID_KEY_UP),    makeNone(),                         makeBleKey(HID_KEY_UP),     makeNone(),                           HIGH, false, false, 0, 0, 0 },
  { PIN_JOY_DOWN,  "JOY_DOWN",  BEH_REPEAT,   TV_SAMSUNG,  makeBleKey(HID_KEY_DOWN),  makeNone(),                         makeBleKey(HID_KEY_DOWN),   makeNone(),                           HIGH, false, false, 0, 0, 0 },
  { PIN_JOY_LEFT,  "JOY_LEFT",  BEH_REPEAT,   TV_SAMSUNG,  makeBleKey(HID_KEY_LEFT),  makeNone(),                         makeBleKey(HID_KEY_LEFT),   makeNone(),                           HIGH, false, false, 0, 0, 0 },
  { PIN_JOY_RIGHT, "JOY_RIGHT", BEH_REPEAT,   TV_SAMSUNG,  makeBleKey(HID_KEY_RIGHT), makeNone(),                         makeBleKey(HID_KEY_RIGHT),  makeNone(),                           HIGH, false, false, 0, 0, 0 },

  // 2x3 Arcade Buttons
  // Top-Left: OK/Enter (tap) | Play/Pause (hold)
  { PIN_BTN_1,     "BTN_1",     BEH_TAP_HOLD, TV_SAMSUNG,  makeBleKey(HID_KEY_ENTER), makeIrSamsung(IR_SAMSUNG_PAUSE),    makeBleKey(HID_KEY_ENTER),  makeConsumer(HID_CONS_PLAY_PAUSE),    HIGH, false, false, 0, 0, 0 },
  // Top-Middle: Volume Up (repeat)
  { PIN_BTN_2,     "BTN_2",     BEH_REPEAT,   TV_SAMSUNG,  makeIrSamsung(IR_SAMSUNG_VOLUP), makeNone(),                   makeInsigniaVolUp(),        makeNone(),                           HIGH, false, false, 0, 0, 0 },
  // Top-Right: Samsung Mode (tap) | Samsung Power IR (2s hold)
  { PIN_BTN_3,     "BTN_3",     BEH_TV_SELECT, TV_SAMSUNG, makeNone(),                makeIrSamsung(IR_SAMSUNG_POWER),    makeNone(),                 makeIrSamsung(IR_SAMSUNG_POWER),      HIGH, false, false, 0, 0, 0 },
  // Bottom-Left: Back (tap) | Home (hold)
  { PIN_BTN_4,     "BTN_4",     BEH_TAP_HOLD, TV_SAMSUNG,  makeBleKey(HID_KEY_ESC),   makeIrSamsung(IR_SAMSUNG_HOME),     makeConsumer(HID_CONS_BACK), makeConsumer(HID_CONS_HOME),         HIGH, false, false, 0, 0, 0 },
  // Bottom-Middle: Volume Down (repeat)
  { PIN_BTN_5,     "BTN_5",     BEH_REPEAT,   TV_SAMSUNG,  makeIrSamsung(IR_SAMSUNG_VOLDN), makeNone(),                   makeInsigniaVolDn(),        makeNone(),                           HIGH, false, false, 0, 0, 0 },
  // Bottom-Right: Insignia Mode (tap) | Insignia Power IR (2s hold)
  { PIN_BTN_6,     "BTN_6",     BEH_TV_SELECT, TV_INSIGNIA, makeNone(),               makeInsigniaPower(),                makeNone(),                 makeInsigniaPower(),                  HIGH, false, false, 0, 0, 0 },

#if ENABLE_ENCODER
  // Optional Rotary Encoder Push-Button: Mute for active TV
  { PIN_ENC_SW,    "ENC_SW",    BEH_REPEAT,   TV_SAMSUNG,  makeIrSamsung(IR_SAMSUNG_MUTE), makeNone(),                    makeInsigniaMute(),         makeNone(),                           HIGH, false, false, 0, 0, 0 },
#endif
};

constexpr size_t NUM_INPUTS = sizeof(inputs) / sizeof(inputs[0]);

constexpr const char* PREFS_NAMESPACE = "joymote";
constexpr const char* PREFS_KEY_TV    = "tv";

Preferences prefs;
IRsend irsend(PIN_IR_LED);
BLEHIDDevice* bleHid = nullptr;
BLECharacteristic* inputReport = nullptr;
BLECharacteristic* consumerReport = nullptr;
volatile bool bleConnected = false;

TvMode activeTv = TV_SAMSUNG;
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

const char* tvName(TvMode tv) {
  return (tv == TV_INSIGNIA) ? "Insignia" : "Samsung";
}

void updateModeLeds() {
  digitalWrite(PIN_LED_SAMSUNG,  activeTv == TV_SAMSUNG  ? HIGH : LOW);
  digitalWrite(PIN_LED_INSIGNIA, activeTv == TV_INSIGNIA ? HIGH : LOW);
}

void blinkModeLed(TvMode tv, uint8_t count = 2) {
  uint8_t pin = (tv == TV_SAMSUNG) ? PIN_LED_SAMSUNG : PIN_LED_INSIGNIA;
  bool wasOn = (activeTv == tv);
  for (uint8_t i = 0; i < count; i++) {
    digitalWrite(pin, wasOn ? LOW : HIGH);
    delay(90);
    digitalWrite(pin, wasOn ? HIGH : LOW);
    delay(90);
  }
}

void flashStatusLed(unsigned long durationMs = 60) {
  ledBlinkUntil = millis() + durationMs;
}

TvMode loadTvMode() {
  prefs.begin(PREFS_NAMESPACE, true);
  uint8_t saved = prefs.getUChar(PREFS_KEY_TV, static_cast<uint8_t>(TV_SAMSUNG));
  prefs.end();
  return (saved == static_cast<uint8_t>(TV_INSIGNIA)) ? TV_INSIGNIA : TV_SAMSUNG;
}

void saveTvMode(TvMode tv) {
  prefs.begin(PREFS_NAMESPACE, false);
  prefs.putUChar(PREFS_KEY_TV, static_cast<uint8_t>(tv));
  prefs.end();
}

void switchToTv(TvMode targetTv) {
  if (activeTv == targetTv) {
    return;
  }
  Serial.printf("[TV] Switching to %s mode — saving & restarting...\n", tvName(targetTv));
  activeTv = targetTv;
  updateModeLeds();
  saveTvMode(targetTv);
  delay(120);
  ESP.restart();
}

// Must be called BEFORE BLEDevice::init()!
void configureBleIdentity() {
  if (activeTv == TV_INSIGNIA) {
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    mac[0] = (mac[0] | 0x02) & 0xFE; // Locally administered, unicast
    mac[4] ^= 0x5A;                  // Distinct from Samsung; avoids mac[5] +2 BT offset overflow
    esp_err_t err = esp_base_mac_addr_set(mac);
    if (err == ESP_OK) {
      Serial.printf("[BLE] Insignia base MAC: %02X:%02X:%02X:%02X:%02X:%02X\n",
                    mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    } else {
      Serial.printf("[BLE] Warning: esp_base_mac_addr_set failed (0x%X)\n", err);
    }
  }
}

void initBleHid() {
  const char* devName = (activeTv == TV_INSIGNIA) ? BLE_NAME_INSIGNIA : BLE_NAME_SAMSUNG;
  BLEDevice::init(devName);

  BLEServer* pServer = BLEDevice::createServer();
  pServer->setCallbacks(new JoyMoteBleCallbacks());

  bleHid = new BLEHIDDevice(pServer);
  inputReport    = bleHid->inputReport(1); // Report ID 1: Keyboard
  consumerReport = bleHid->inputReport(2); // Report ID 2: Consumer Control

  bleHid->manufacturer()->setValue("JoyMote");
  bleHid->pnp(0x02, 0x05AC, 0x820A, 0x0210);
  bleHid->hidInfo(0x00, 0x01);

  BLESecurity* pSecurity = new BLESecurity();
  pSecurity->setAuthenticationMode(ESP_LE_AUTH_BOND);
  pSecurity->setCapability(ESP_IO_CAP_NONE);

  bleHid->reportMap(const_cast<uint8_t*>(HID_REPORT_MAP), sizeof(HID_REPORT_MAP));
  bleHid->startServices();

  BLEAdvertising* pAdvertising = pServer->getAdvertising();
  pAdvertising->setAppearance(HID_KEYBOARD);
  pAdvertising->addServiceUUID(bleHid->hidService()->getUUID());
  pAdvertising->start();

  bleHid->setBatteryLevel(100);
  Serial.printf("[BLE] Advertising as '%s' — pair in %s Bluetooth settings.\n", devName, tvName(activeTv));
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

  Serial.printf("[BLE-KBD] %s -> HID 0x%02X\n", label, keycode);
}

void sendBleConsumer(const char* label, uint16_t usage) {
  if (!bleConnected || consumerReport == nullptr) {
    Serial.printf("[BLE] Not paired/connected, skipped %s (Consumer 0x%04X)\n", label, usage);
    return;
  }

  uint8_t report[2] = {
    static_cast<uint8_t>(usage & 0xFF),
    static_cast<uint8_t>((usage >> 8) & 0xFF)
  };
  consumerReport->setValue(report, sizeof(report));
  consumerReport->notify();

  delay(25);

  uint8_t release[2] = { 0, 0 };
  consumerReport->setValue(release, sizeof(release));
  consumerReport->notify();

  Serial.printf("[BLE-CON] %s -> Usage 0x%04X\n", label, usage);
}

void sendIrSamsung(const char* label, uint64_t code) {
  irsend.sendSAMSUNG(code, 32);
  Serial.printf("[IR-SAMSUNG] %s -> 0x%llX\n", label, static_cast<unsigned long long>(code));
}

void sendIrNec(const char* label, uint64_t code) {
  irsend.sendNEC(code, 32);
  Serial.printf("[IR-NEC] %s -> 0x%llX\n", label, static_cast<unsigned long long>(code));
}

void sendInsigniaVolumeOrMute(const char* label, uint16_t consumerUsage, uint64_t necCode) {
#if INSIGNIA_VOLUME_OVER_IR
  sendIrNec(label, necCode);
#else
  if (bleConnected && consumerReport != nullptr) {
    sendBleConsumer(label, consumerUsage);
  } else {
    sendIrNec(label, necCode);
  }
#endif
}

void sendInsigniaPower(const char* label) {
  sendIrNec(label, IR_INSIGNIA_POWER);
#if INSIGNIA_SEND_ALT_POWER_IR
  delay(80);
  sendIrNec(label, IR_INSIGNIA_POWER_ALT);
#endif
}

void executeAction(const char* label, const Action& act) {
  if (act.type == ACT_NONE) {
    return;
  }
  flashStatusLed();
  switch (act.type) {
    case ACT_BLE_KEY:
      sendBleKey(label, act.bleKey);
      break;
    case ACT_BLE_CONSUMER:
      sendBleConsumer(label, act.consumer);
      break;
    case ACT_IR_SAMSUNG:
      sendIrSamsung(label, act.irCode);
      break;
    case ACT_IR_NEC:
      sendIrNec(label, act.irCode);
      break;
    case ACT_INSIGNIA_VOL_UP:
      sendInsigniaVolumeOrMute(label, HID_CONS_VOL_UP, IR_INSIGNIA_VOLUP);
      break;
    case ACT_INSIGNIA_VOL_DN:
      sendInsigniaVolumeOrMute(label, HID_CONS_VOL_DOWN, IR_INSIGNIA_VOLDN);
      break;
    case ACT_INSIGNIA_MUTE:
      sendInsigniaVolumeOrMute(label, HID_CONS_MUTE, IR_INSIGNIA_MUTE);
      break;
    case ACT_INSIGNIA_POWER:
      sendInsigniaPower(label);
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
  delay(300);
  Serial.println("\n=== JoyMote (Arduino Nano ESP32 — Samsung + Insignia Fire TV) ===");

  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_STATUS_LED, LOW);

  pinMode(PIN_LED_SAMSUNG, OUTPUT);
  pinMode(PIN_LED_INSIGNIA, OUTPUT);

  // Load saved TV mode and illuminate active button immediately
  activeTv = loadTvMode();
  updateModeLeds();
  Serial.printf("[TV] Active profile: %s\n", tvName(activeTv));

  // Init 38 kHz IR blaster
  irsend.begin();

  // Init joystick & button inputs; seed initial state so a button held across
  // ESP.restart() does not re-trigger immediately on boot.
  for (size_t i = 0; i < NUM_INPUTS; i++) {
    pinMode(inputs[i].pin, INPUT_PULLUP);
    bool raw = digitalRead(inputs[i].pin);
    inputs[i].lastRawState = raw;
    inputs[i].stablePressed = (raw == LOW);
    inputs[i].longPressFired = inputs[i].stablePressed;
    inputs[i].lastDebounceTime = millis();
    inputs[i].pressStartTime = millis();
    inputs[i].lastRepeatTime = millis();
  }

#if ENABLE_ENCODER
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  lastEncState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEncoderISR, CHANGE);
#endif

  // Configure per-TV BLE MAC strictly before BLEDevice::init()
  configureBleIdentity();
  initBleHid();
}

void loop() {
  unsigned long now = millis();
  updateStatusLed(now);

  // 1. Poll joystick & arcade buttons
  for (size_t i = 0; i < NUM_INPUTS; i++) {
    InputMapping& inp = inputs[i];
    bool rawState = digitalRead(inp.pin); // LOW when pressed

    if (rawState != inp.lastRawState) {
      inp.lastDebounceTime = now;
      inp.lastRawState = rawState;
    }

    if ((now - inp.lastDebounceTime) <= DEBOUNCE_MS) {
      continue;
    }

    bool isPressed = (rawState == LOW);
    const Action& tapAction  = (activeTv == TV_INSIGNIA) ? inp.insigniaTap  : inp.samsungTap;
    const Action& holdAction = (activeTv == TV_INSIGNIA) ? inp.insigniaHold : inp.samsungHold;

    switch (inp.behavior) {
      case BEH_REPEAT:
        if (isPressed && !inp.stablePressed) {
          inp.stablePressed = true;
          inp.pressStartTime = now;
          inp.lastRepeatTime = now;
          executeAction(inp.label, tapAction);
        } else if (isPressed && inp.stablePressed) {
          if ((now - inp.pressStartTime) >= HOLD_DELAY_MS &&
              (now - inp.lastRepeatTime) >= REPEAT_RATE_MS) {
            inp.lastRepeatTime = now;
            executeAction(inp.label, tapAction);
          }
        } else if (!isPressed && inp.stablePressed) {
          inp.stablePressed = false;
        }
        break;

      case BEH_TAP_HOLD:
        if (isPressed && !inp.stablePressed) {
          inp.stablePressed = true;
          inp.longPressFired = false;
          inp.pressStartTime = now;
        } else if (isPressed && inp.stablePressed && !inp.longPressFired) {
          if ((now - inp.pressStartTime) >= HOLD_ACTION_MS) {
            inp.longPressFired = true;
            executeAction(inp.label, holdAction);
          }
        } else if (!isPressed && inp.stablePressed) {
          inp.stablePressed = false;
          if (!inp.longPressFired) {
            executeAction(inp.label, tapAction);
          }
          inp.longPressFired = false;
        }
        break;

      case BEH_TV_SELECT:
        if (isPressed && !inp.stablePressed) {
          inp.stablePressed = true;
          inp.longPressFired = false;
          inp.pressStartTime = now;
        } else if (isPressed && inp.stablePressed && !inp.longPressFired) {
          if ((now - inp.pressStartTime) >= POWER_HOLD_MS) {
            inp.longPressFired = true;
            if (inp.targetTv == TV_SAMSUNG) {
              executeAction("PWR_SAMSUNG", makeIrSamsung(IR_SAMSUNG_POWER));
            } else {
              executeAction("PWR_INSIGNIA", makeInsigniaPower());
            }
            blinkModeLed(inp.targetTv, 2);
            if (activeTv != inp.targetTv) {
              switchToTv(inp.targetTv);
            }
          }
        } else if (!isPressed && inp.stablePressed) {
          inp.stablePressed = false;
          if (!inp.longPressFired && activeTv != inp.targetTv) {
            switchToTv(inp.targetTv);
          }
          inp.longPressFired = false;
        }
        break;
    }
  }

  // 2. Process optional rotary encoder detents (Volume Up/Down for active TV)
#if ENABLE_ENCODER
  int32_t ticks = 0;
  noInterrupts();
  if (encoderTicks >= ENCODER_STEPS_PER_DET || encoderTicks <= -ENCODER_STEPS_PER_DET) {
    ticks = encoderTicks / ENCODER_STEPS_PER_DET;
    encoderTicks -= ticks * ENCODER_STEPS_PER_DET;
  }
  interrupts();

  while (ticks > 0) {
    if (activeTv == TV_INSIGNIA) {
      executeAction("ENC_CW", makeInsigniaVolUp());
    } else {
      executeAction("ENC_CW", makeIrSamsung(IR_SAMSUNG_VOLUP));
    }
    ticks--;
  }
  while (ticks < 0) {
    if (activeTv == TV_INSIGNIA) {
      executeAction("ENC_CCW", makeInsigniaVolDn());
    } else {
      executeAction("ENC_CCW", makeIrSamsung(IR_SAMSUNG_VOLDN));
    }
    ticks++;
  }
#endif
}
