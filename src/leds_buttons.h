#ifndef LEDS_BUTTONS_H
#define LEDS_BUTTONS_H

#include <Arduino.h>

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
