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
    LED_MODE_BLINK_FAST
};

void initLedsAndButtons();
void setXiaoLedMode(LedMode mode);
void setWioLedMode(LedMode mode);
void setExternalLedMode(LedMode mode);
void updateLedsAndButtons();
void triggerWioLoRaBlink();
bool getWioButtonRawState();
bool getExternalButtonRawState();

#endif // LEDS_BUTTONS_H
