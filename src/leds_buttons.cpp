#include "leds_buttons.h"
#include "config.h"
#include "time_sync_lora.h"
#include "audio_utils.h"
#include "ota.h"
#include "file_storage.h"

// Pin mappings:
// WIO_LED (green, active-HIGH) is on GPIO 48, unshared (primary status LED)
// XIAO_LED (yellow, active-LOW) is on GPIO 21, shared with Wio button (active-LOW) (secondary status LED)
#define WIO_LED_PIN   48  // Unshared Green LED (active-HIGH)
#define XIAO_LED_PIN  21  // Shared with Wio button (active-LOW)
#define BLINK_SLOW_PERIOD 1200  // (ms) full-period time for slow blink (e.g. 1000 ms = 1 Hz)
#define BLINK_FAST_PERIOD 200

static LedMode xiaoLedMode = LED_MODE_OFF;
static LedMode wioLedMode = LED_MODE_ON;
static LedMode extLedMode = LED_MODE_OFF;
static uint32_t wioLedLoRaBlinkEndTime = 0;

void triggerWioLoRaBlink() {
    wioLedLoRaBlinkEndTime = millis() + 1000;
}

static bool lastButtonState = HIGH;
static bool lastExtButtonState = HIGH;

void initLedsAndButtons() {
    // Initialize WIO_LED (GPIO 48, unshared) as output
    pinMode(WIO_LED_PIN, OUTPUT);
    digitalWrite(WIO_LED_PIN, LOW); // Off (active-HIGH)

    // Initialize XIAO_LED (GPIO 21, shared with button) as input pull-up (so it's off and ready for button reading)
    pinMode(XIAO_LED_PIN, INPUT_PULLUP);
    
    // Initialize External status LED (GPIO 43, active-HIGH)
    pinMode(EXT_LED_PIN, OUTPUT);
    digitalWrite(EXT_LED_PIN, LOW); // Off (active-HIGH)

    // Initialize External push button (GPIO 44, active-LOW)
    pinMode(EXT_BUTTON_PIN, INPUT_PULLUP);

    lastButtonState = HIGH;
    lastExtButtonState = HIGH;
}

void setXiaoLedMode(LedMode mode) {
    // Only WIO_LED (48) is unshared and can have permanently-on mode.
    // If the user tries to set LED_MODE_ON for XIAO_LED (21, shared),
    // treat it as slow blink or off to prevent blocking the button permanently.
    if (mode == LED_MODE_ON) {
        xiaoLedMode = LED_MODE_BLINK_SLOW;
    } else {
        xiaoLedMode = mode;
    }
}

void setWioLedMode(LedMode mode) {
    wioLedMode = mode;
}

void setExternalLedMode(LedMode mode) {
    extLedMode = mode;
}

bool getWioButtonRawState() {
    return lastButtonState;
}

bool getExternalButtonRawState() {
    return lastExtButtonState;
}

void updateLedsAndButtons() {
    uint32_t now = millis();
    
    // 1. Process WIO_LED (GPIO 48, unshared, active-HIGH)
    bool wioLedOn = false;
    
    LedMode currentWioMode = wioLedMode;
    if (now < wioLedLoRaBlinkEndTime) {
        currentWioMode = LED_MODE_BLINK_SLOW;
    }

    if (currentWioMode == LED_MODE_ON) {
        wioLedOn = true;
    } else if (currentWioMode == LED_MODE_BLINK_SLOW) {
        wioLedOn = ((now % BLINK_SLOW_PERIOD) < (BLINK_SLOW_PERIOD / 2.0));
    } else if (currentWioMode == LED_MODE_BLINK_FAST) {
        wioLedOn = ((now % BLINK_FAST_PERIOD) < (BLINK_FAST_PERIOD / 2.0));
    }

    // 2. Process XIAO_LED (GPIO 21, shared with button, active-LOW)
    bool xiaoLedOn = false;
    
    if (xiaoLedMode == LED_MODE_BLINK_SLOW) {
        xiaoLedOn = ((now % BLINK_SLOW_PERIOD) < (BLINK_SLOW_PERIOD / 2.0));
    } else if (xiaoLedMode == LED_MODE_BLINK_FAST) {
        xiaoLedOn = ((now % BLINK_FAST_PERIOD) < (BLINK_FAST_PERIOD / 2.0));
    }

    // 3. Process External LED (GPIO 43, unshared, active-HIGH)
    bool extLedOn = false;
    
    if (extLedMode == LED_MODE_ON) {
        extLedOn = true;
    } else if (extLedMode == LED_MODE_BLINK_SLOW) {
        extLedOn = ((now % BLINK_SLOW_PERIOD) < (BLINK_SLOW_PERIOD / 2.0));
    } else if (extLedMode == LED_MODE_BLINK_FAST) {
        extLedOn = ((now % BLINK_FAST_PERIOD) < (BLINK_FAST_PERIOD / 2.0));
    }

    // Control the WIO_LED (GPIO 48, unshared, active-HIGH)
    if (wioLedOn) {
        digitalWrite(WIO_LED_PIN, HIGH); // Turn ON (active-HIGH)
    } else {
        digitalWrite(WIO_LED_PIN, LOW);  // Turn OFF
    }

    // Control the External LED (GPIO 43, unshared, active-HIGH)
    if (extLedOn) {
        digitalWrite(EXT_LED_PIN, HIGH); // Turn ON (active-HIGH)
    } else {
        digitalWrite(EXT_LED_PIN, LOW);  // Turn OFF
    }

    // Control the XIAO_LED (GPIO 21, shared with button, active-LOW)
    if (xiaoLedOn) {
        // Turn XIAO_LED ON (drive LOW)
        pinMode(XIAO_LED_PIN, OUTPUT);
        digitalWrite(XIAO_LED_PIN, LOW);
        // Do NOT read the button in this phase (it would read LOW regardless of press)
    } else {
        // Turn XIAO_LED OFF (configure as INPUT_PULLUP)
        pinMode(XIAO_LED_PIN, INPUT_PULLUP);
        // Read the button state (active-LOW)
        lastButtonState = digitalRead(XIAO_LED_PIN);
    }

    // Read the External Button state (active-LOW)
    lastExtButtonState = digitalRead(EXT_BUTTON_PIN);
}

// Button instances
ButtonDebouncer wioButton("WioButton");
ButtonDebouncer extButton("ExtButton");

// External configurations and state variables
extern TimeSyncLoRa::NodeConfig targetNodeConfigs[5];
extern uint32_t playStartTime;

// Callback functions
void onButtonSingleClick() {
  if (TimeSyncLoRa::radioMode > 0) {
    if (NODE_ID == NODE_A) {
      if (!mp3Files.empty()) {
        int idx = random(0, mp3Files.size());
        String target = "/" + mp3Files[idx];
        TimeSyncLoRa::broadcastPlayTrigger(target.c_str(), targetPlaybackDelayMs, targetNodeConfigs);
      } else {
        Serial.println("[Button] Master single-press: No MP3 files in LittleFS to broadcast!");
      }
    } else {
      Serial.println("[Button] Slave single-press: Playing random bird sound...");
      stopAudioStreams();
      playRandomSound();
      playStartTime = millis();
    }
  } else {
    Serial.println("[Button] Single-press detected! Playing random bird sound...");
    stopAudioStreams();
    playRandomSound();
    playStartTime = millis();
  }
}

void onButtonDoubleClick() {
  float curVol = getTargetVolume_log();
  if (curVol < 0.05f) setTargetVolume_log(0.05f);
  else if (curVol < 0.10f) setTargetVolume_log(0.10f);
  else if (curVol < 0.20f) setTargetVolume_log(0.20f);
  else if (curVol < 0.50f) setTargetVolume_log(0.50f);
  else setTargetVolume_log(VOLUME_LOG_MIN);
  
  if (out) {
    out->SetVolumeGain(getTargetVolume_log());
  }
  Serial.printf("[Button] Cycled Volume Gain to: %.3f\n", getTargetVolume_log());
}

void onButtonLongPress() {
  Serial.println("[Button] Long press detected! Entering OTA Mode.");
  for (int i = 0; i < 8; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(80);
    digitalWrite(LED_PIN, LOW);
    delay(80);
  }
  enterOTAMode();
}

void onButtonFiveClicks() {
  Serial.println("[Button] Rapid 5-click toggle detected! Resetting ESP32...");
  for (int i = 0; i < 6; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(50);
    digitalWrite(LED_PIN, LOW);
    delay(50);
  }
  ESP.restart();
}
