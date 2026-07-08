#include "leds_buttons.h"
#include "config.h"

// Pin mappings:
// WIO_LED (yellow, active-LOW) is on GPIO 21, shared with Wio button (active-LOW)
// XIAO_LED (green, active-HIGH) is on GPIO 48, unshared
#define WIO_LED_PIN   21  // Shared with Wio button (active-LOW)
#define XIAO_LED_PIN  48  // Unshared Green LED (active-HIGH)
#define BLINK_SLOW_PERIOD 1200  // (ms) full-period time for slow blink (e.g. 1000 ms = 1 Hz)
#define BLINK_FAST_PERIOD 200

static LedMode xiaoLedMode = LED_MODE_OFF;
static LedMode wioLedMode = LED_MODE_OFF;

static bool lastButtonState = HIGH;

void initLedsAndButtons() {
    // Initialize WIO_LED (GPIO 21) as input pull-up (so it's off and ready for button reading)
    pinMode(WIO_LED_PIN, INPUT_PULLUP);
    
    // Initialize XIAO_LED (GPIO 48) as output
    pinMode(XIAO_LED_PIN, OUTPUT);
    digitalWrite(XIAO_LED_PIN, LOW); // Off (active-HIGH)
    
    lastButtonState = HIGH;
}

void setXiaoLedMode(LedMode mode) {
    xiaoLedMode = mode;
}

void setWioLedMode(LedMode mode) {
    // Only XIAO_LED is unshared and can have permanently-on mode.
    // If the user tries to set LED_MODE_ON for WIO_LED (shared),
    // treat it as slow blink or off to prevent blocking the button permanently.
    if (mode == LED_MODE_ON) {
        wioLedMode = LED_MODE_BLINK_SLOW;
    } else {
        wioLedMode = mode;
    }
}

bool getWioButtonRawState() {
    return lastButtonState;
}

void updateLedsAndButtons() {
    uint32_t now = millis();
    
    // 1. Process WIO_LED (GPIO 21, shared with button, active-LOW)
    bool wioLedOn = false;
    
    // This LED is NOT able to be permanently on due to share button logic 
    if (wioLedMode == LED_MODE_BLINK_SLOW) {
        wioLedOn = ((now % BLINK_SLOW_PERIOD) < (BLINK_SLOW_PERIOD / 2.0));
    } else if (wioLedMode == LED_MODE_BLINK_FAST) {
        wioLedOn = ((now % BLINK_FAST_PERIOD) < (BLINK_FAST_PERIOD / 2.0));
    }

    // 2. Process XIAO_LED (GPIO 48, unshared, active-HIGH)
    bool xiaoLedOn = false;
    
    if (xiaoLedMode == LED_MODE_ON) {
        xiaoLedOn = true;
    } else if (xiaoLedMode == LED_MODE_BLINK_SLOW) {
        xiaoLedOn = ((now % BLINK_SLOW_PERIOD) < (BLINK_SLOW_PERIOD / 2.0));
    } else if (xiaoLedMode == LED_MODE_BLINK_FAST) {
        xiaoLedOn = ((now % BLINK_FAST_PERIOD) < (BLINK_FAST_PERIOD / 2.0));
    }

    // Control the XIAO_LED (GPIO 48, unshared, active-HIGH)
    if (xiaoLedOn) {
        digitalWrite(XIAO_LED_PIN, HIGH); // Turn ON (active-HIGH)
    } else {
        digitalWrite(XIAO_LED_PIN, LOW);  // Turn OFF
    }

    // Control the WIO_LED (GPIO 21, shared with button, active-LOW)
    if (wioLedOn) {
        // Turn WIO_LED ON (drive LOW)
        pinMode(WIO_LED_PIN, OUTPUT);
        digitalWrite(WIO_LED_PIN, LOW);
        // Do NOT read the button in this phase (it would read LOW regardless of press)
    } else {
        // Turn WIO_LED OFF (configure as INPUT_PULLUP)
        pinMode(WIO_LED_PIN, INPUT_PULLUP);
        // Read the button state (active-LOW)
        lastButtonState = digitalRead(WIO_LED_PIN);
    }
    

}
