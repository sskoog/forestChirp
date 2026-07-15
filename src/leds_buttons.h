#ifndef LEDS_BUTTONS_H
#define LEDS_BUTTONS_H

#include <Arduino.h>

// Button Debounce & Timing Configs
#define BUTTON_DEBOUNCE_MS     100   // Debounce filter time in ms
#define BUTTON_CLICK_TIMEOUT   400   // Multiple clicks collection window in ms
#define BUTTON_LONG_PRESS_MS   3000  // Duration required for a long-press in ms

enum LedMode {
    LED_MODE_OFF,
    LED_MODE_ON,
    LED_MODE_BLINK_SLOW,
    LED_MODE_BLINK_FAST,
    LED_MODE_BLINK_SUPERSLOW
};

void initLedsAndButtons();
void setXiaoLedMode(LedMode mode);
void setWioLedMode(LedMode mode);
void setExternalLedMode(LedMode mode);
void updateLedsAndButtons();
void triggerWioLoRaBlink();
bool getWioButtonRawState();
bool getExternalButtonRawState();

// Button callbacks (internally triggered by debouncer)
void onButtonSingleClick();
void onButtonDoubleClick();
void onButtonFiveClicks();
void onButtonLongPress();

class ButtonDebouncer {
public:
    bool debouncedState = HIGH;
    bool lastRawState = HIGH;
    uint32_t lastDebounceTime = 0;
    
    uint32_t pressTime = 0;
    bool heldChecked = false;
    uint32_t lastClickTime = 0;
    int clickCount = 0;
    bool clickTimerActive = false;
    const char* name;

    ButtonDebouncer(const char* btnName) : name(btnName) {}

    void update(bool rawState, uint32_t debounceMs, uint32_t longPressMs) {
        if (rawState != lastRawState) {
            lastDebounceTime = millis();
        }
        lastRawState = rawState;
        
        if ((millis() - lastDebounceTime) >= debounceMs) {
            if (rawState != debouncedState) {
                debouncedState = rawState;
                
                if (debouncedState == LOW) {
                    pressTime = millis();
                    heldChecked = false;
                } else {
                    uint32_t holdDuration = millis() - pressTime;
                    if (holdDuration < longPressMs) {
                        clickCount++;
                        lastClickTime = millis();
                        clickTimerActive = true;
                    }
                }
            }
        }
        
        if (debouncedState == LOW && !heldChecked) {
            if ((millis() - pressTime) >= longPressMs) {
                heldChecked = true;
                Serial.printf("[%s] Long press triggered.\n", name);
                onButtonLongPress();
            }
        }
        
        if (clickTimerActive && (millis() - lastClickTime >= BUTTON_CLICK_TIMEOUT)) {
            if (clickCount == 1) {
                Serial.printf("[%s] Single click triggered.\n", name);
                onButtonSingleClick();
            } else if (clickCount == 2) {
                Serial.printf("[%s] Double click triggered.\n", name);
                onButtonDoubleClick();
            } else if (clickCount >= 5) {
                Serial.printf("[%s] Five clicks triggered.\n", name);
                onButtonFiveClicks();
            }
            clickCount = 0;
            clickTimerActive = false;
        }
    }
};

extern ButtonDebouncer wioButton;
extern ButtonDebouncer extButton;

#endif // LEDS_BUTTONS_H
