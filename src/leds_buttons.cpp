#include "leds_buttons.h"
#include "config.h"
#include "time_sync_lora.h"
#include "audio_utils.h"
#include "ota.h"
#include "file_storage.h"

extern void toggleDlnaMode();

// Pin mappings:
// WIO_LED (green, active-HIGH) is on GPIO 48, unshared (primary status LED)
// XIAO_LED (yellow, active-LOW) is on GPIO 21, shared with Wio button (active-LOW) (secondary status LED)
#define WIO_LED_PIN   48  // Unshared Green LED (active-HIGH)
#define XIAO_LED_PIN  21  // Shared with Wio button (active-LOW)
#define BLINK_SLOW_PERIOD 1200  // (ms) full-period time for slow blink (e.g. 1000 ms = 1 Hz)
#define BLINK_FAST_PERIOD 200
#define BLINK_SUPERSLOW_PERIOD 3000
#define BLINK_DUTY_MEDIUM 5
#define BLINK_DUTY_LOW 30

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

    // Initialize External push button (GPIO 44, active-LOW, activate internal pull-up)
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
        wioLedOn = ((now % BLINK_SLOW_PERIOD) < (BLINK_SLOW_PERIOD / BLINK_DUTY_MEDIUM));
    } else if (currentWioMode == LED_MODE_BLINK_FAST) {
        wioLedOn = ((now % BLINK_FAST_PERIOD) < (BLINK_FAST_PERIOD / BLINK_DUTY_MEDIUM));
    } else if (currentWioMode == LED_MODE_BLINK_SUPERSLOW) {
        wioLedOn = ((now % BLINK_SUPERSLOW_PERIOD) < (BLINK_SUPERSLOW_PERIOD / BLINK_DUTY_LOW));
    }
 
    // 2. Process XIAO_LED (GPIO 21, shared with button, active-LOW)
    bool xiaoLedOn = false;
    
    if (xiaoLedMode == LED_MODE_BLINK_SLOW) {
        xiaoLedOn = ((now % BLINK_SLOW_PERIOD) < (BLINK_SLOW_PERIOD / BLINK_DUTY_MEDIUM));
    } else if (xiaoLedMode == LED_MODE_BLINK_FAST) {
        xiaoLedOn = ((now % BLINK_FAST_PERIOD) < (BLINK_FAST_PERIOD / BLINK_DUTY_MEDIUM));
    } else if (xiaoLedMode == LED_MODE_BLINK_SUPERSLOW) {
        xiaoLedOn = ((now % BLINK_SUPERSLOW_PERIOD) < (BLINK_SUPERSLOW_PERIOD / BLINK_DUTY_LOW));
    }
 
    // 3. Process External LED (GPIO 43, unshared, active-HIGH)
    bool extLedOn = false;
    
    if (extLedMode == LED_MODE_ON) {
        extLedOn = true;
    } else if (extLedMode == LED_MODE_BLINK_SLOW) {
        extLedOn = ((now % BLINK_SLOW_PERIOD) < (BLINK_SLOW_PERIOD / BLINK_DUTY_MEDIUM));
    } else if (extLedMode == LED_MODE_BLINK_FAST) {
        extLedOn = ((now % BLINK_FAST_PERIOD) < (BLINK_FAST_PERIOD / BLINK_DUTY_MEDIUM));
    } else if (extLedMode == LED_MODE_BLINK_SUPERSLOW) {
        extLedOn = ((now % BLINK_SUPERSLOW_PERIOD) < (BLINK_SUPERSLOW_PERIOD / BLINK_DUTY_LOW));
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

// Callback functions
void onButtonSingleClick() {
  if (TimeSyncLoRa::radioMode > 0) {
    if (NODE_ID == NODE_A) {
      String target = getRandomNonSystemFile();
      if (target != "") {
        target = "/" + target;
        TimeSyncLoRa::broadcastPlayTrigger(target.c_str(), targetPlaybackDelay_ms, targetNodeConfigs);
      } else {
        Serial.println("[Button] Master single-press: No non-system MP3 files to broadcast!");
      }
    } else {
      Serial.println("[Button] Slave single-press: Playing random bird sound...");
      playRandomSound();
    }
  } else {
    Serial.println("[Button] Single-press detected! Playing random bird sound...");
    playRandomSound();
  }
}

void onButtonDoubleClick() {
  Serial.println("[Button] Double-press: Toggling DLNA Mode...");
  toggleDlnaMode();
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
