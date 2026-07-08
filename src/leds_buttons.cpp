#include "leds_buttons.h"
#include "config.h"

// Pin mappings:
// WIO_LED (yellow, active-LOW) is on GPIO 21, shared with Wio button (active-LOW)
// XIAO_LED (green, active-HIGH) is on GPIO 48, unshared
#define WIO_LED_PIN   21  // Shared with Wio button (active-LOW)
#define XIAO_LED_PIN  48  // Unshared Green LED (active-HIGH)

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
    
    if (wioLedMode == LED_MODE_BLINK_SLOW) {
        // 1.5 Hz -> 666 ms period, 333 ms half-period
        wioLedOn = ((now % 666) < 333);
    } else if (wioLedMode == LED_MODE_BLINK_FAST) {
        // 5 Hz -> 200 ms period, 100 ms half-period
        wioLedOn = ((now % 200) < 100);
    }
    
    // Control the shared pin and read the button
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
    
    // 2. Process XIAO_LED (GPIO 48, unshared, active-HIGH)
    bool xiaoLedOn = false;
    
    if (xiaoLedMode == LED_MODE_ON) {
        xiaoLedOn = true;
    } else if (xiaoLedMode == LED_MODE_BLINK_SLOW) {
        xiaoLedOn = ((now % 666) < 333);
    } else if (xiaoLedMode == LED_MODE_BLINK_FAST) {
        xiaoLedOn = ((now % 200) < 100);
    }
    
    if (xiaoLedOn) {
        digitalWrite(XIAO_LED_PIN, HIGH); // Turn ON (active-HIGH)
    } else {
        digitalWrite(XIAO_LED_PIN, LOW);  // Turn OFF
    }
}
