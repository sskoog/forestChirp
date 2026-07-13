#ifndef ADC_H
#define ADC_H

#include <Arduino.h>

// Battery Divider Constants (Dual-Use Telemetry)
// PCBA has a 100k pull-up (R23) and 1k series resistor (R26) in series.
// We permanently connect a 22k pull-down to Ground from the Mute header.
#define BATTERY_R_UP    101000.0f   // 100k (R23) + 1k (R26) = 101k Ohm
#define BATTERY_R_DOWN  22000.0f    // 22k Ohm external pull-down
#define BATTERY_DIVIDER_RATIO ((BATTERY_R_UP + BATTERY_R_DOWN) / BATTERY_R_DOWN) // (101 + 22) / 22 = 5.5909 ratio


// Exposed functions
int getPot1_raw();
int getPot2_raw();
float getPot1_scaled();
float getPot2_scaled();
float getPot1_log();
float getPot2_log();
uint16_t getPot1_uint16();
uint16_t getPot2_uint16();
uint8_t getPot1_uint8();
uint8_t getPot2_uint8();
float getPot1_pct();
float getPot2_pct();
uint8_t getPot1_mode();
uint8_t getPot2_mode();
float getPot1_frequency();
float getPot1_volume();
float getVbat();
const char* getBatteryChargeLevel();
float readCPUTemperature();
void detect_potentiometers();

// Update ADC readings (called by hardware task)
void updateAdcReadings();
void initAdcReadings();


#define ADC_RINGBUFFER_SIZE 21  // Number of elements (length) in backbone of ADC sampling ringbuffer
#define ADC_TASK_FREQ_HZ 50     // (Hz) Execution frequency of ADC task

// Struct/buffer definitions so that main.cpp can access and pre-fill them
struct AdcRingBuffer {
  volatile uint16_t buffer[ADC_RINGBUFFER_SIZE] = {0};
  volatile int head = 0;
  volatile int count = 0;
  
  void push(uint16_t val) {
    buffer[head] = val;
    head = (head + 1) % ADC_RINGBUFFER_SIZE;
    if (count < ADC_RINGBUFFER_SIZE) count++;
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

extern int pot1_r1;
extern int pot1_r2;
extern int pot2_r1;
extern int pot2_r2;

extern AdcRingBuffer pot1Buffer;
extern AdcRingBuffer pot2Buffer;
extern AdcRingBuffer vbatBuffer;

#endif // ADC_H
