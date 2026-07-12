#ifndef ADC_H
#define ADC_H

#include <Arduino.h>

// Exposed functions
int readPot1_raw();
int readPot2_raw();
float readPot1_scaled();
float readPot2_scaled();
float getPot1_scaled();
float getPot2_scaled();
uint16_t readPot1_uint16();
uint16_t readPot2_uint16();
uint8_t readPot1_uint8();
uint8_t readPot2_uint8();
float getPotFrequency();
float getPotVolume();
float getVbat();
const char* getBatteryChargeLevel();
float readCPUTemperature();

// Update ADC readings (called by hardware task)
void updateAdcReadings();

// Struct/buffer definitions so that main.cpp can access and pre-fill them
struct AdcRingBuffer {
  volatile uint16_t buffer[21] = {0};
  volatile int head = 0;
  volatile int count = 0;
  
  void push(uint16_t val) {
    buffer[head] = val;
    head = (head + 1) % 21;
    if (count < 21) count++;
  }
  
  float getAverage() const {
    if (count == 0) return 0.0f;
    uint32_t sum = 0;
    for (int i = 0; i < count; i++) {
      sum += buffer[i];
    }
    return (float)sum / count;
  }
};

extern AdcRingBuffer pot1Buffer;
extern AdcRingBuffer pot2Buffer;
extern AdcRingBuffer vbatBuffer;

#endif // ADC_H
