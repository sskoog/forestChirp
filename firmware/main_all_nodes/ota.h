#ifndef OTA_H
#define OTA_H

#include <Arduino.h>

extern bool otaModeActive;
extern uint32_t otaStartTime;

void enterOTAMode();
void handleOTAServer();
void checkOtaTimeout();

#endif // OTA_H
