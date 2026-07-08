#include "adc.h"
#include "config.h"
#include "audio_output.h"
#include <driver/temp_sensor.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>

extern volatile int loraSpiActiveCount;

// External variables defined in main.cpp
extern volatile bool ampIsUnmuted;
extern FilteredAudioOutputI2S *out;
extern float getTargetVolume_log();
extern void setTargetVolume_log(float vol);
extern volatile float toneFrequency;
extern volatile int currentDspMode;

AdcRingBuffer pot1Buffer;
AdcRingBuffer pot2Buffer;
AdcRingBuffer vbatBuffer;

int readPot1_raw() {
  // Return pot1 raw ADC value (average of last five samples)
  // 12 bit resolution: Range 0 - 4095.
  return pot1Buffer.getAverage();
}
float readPot1_scaled() {
  // Return pot1 as float in range 0 .. 1
  return pot1Buffer.getAverage() / 4095.0f;
}
uint16_t readPot1_uint16() {
  // Return pot1 as uint16_t in range 0 .. 65535
  return pot1Buffer.getAverage() * 16;
}

int readPot2_raw() {
  // Return pot1 raw ADC value (average of last five samples)
  return pot2Buffer.getAverage();
}
float readPot2_scaled() {
  // Return pot2 as float in range 0 .. 1
  return readPot2_raw() / 4095.0f;
}
uint16_t readPot2_uint16() {
  // Return pot2 as uint16_t in range 0 .. 65535
  return pot2Buffer.getAverage() * 16;
}

float getPotFrequency() {
  // Get FIR-filtered pot1 raw value (0-4095)
  float raw = readPot1_raw();
  // Scale to float, range 0..1
  float x = raw / 4095.0f;
  // Scale 0..1 to target frequency range
  float f_min = 30.0f;
  float f_max = 10000.0f;
  return x * (f_max - f_min) + f_min;
}

float getPotVolume() {
  // Read and constrain raw pot value (0-4095)
  float raw = constrain((float)readPot2_raw(), 0.0f, 4095.0f);
  
  // Scale to 0-1 range
  float y = raw / 4095.0f;
  
  // 5% deadband at the bottom of the pot rotation for mute
  const float mute_threshold = 0.05f;
  if (y < mute_threshold) {
      return 0.0f;
  }
  
  // Map the remaining 95% of pot rotation [0.05, 1.0] to [0.0, 1.0] for the active log scale
  float z = (y - mute_threshold) / (1.0f - mute_threshold);
  z = constrain(z, 0.0f, 1.0f);
  
  // Logarithmic volume scaling from 0.01 (min audible) to 0.5 (max output limit)
  const float vol_min = 0.01f;
  const float vol_max = 0.5f;
  float y_out = vol_min * powf(vol_max / vol_min, z);
  
  return constrain(y_out, vol_min, vol_max);
}

float readVbat() {
  const char* socRegion = "UNKNOWN";
  float avgRaw = vbatBuffer.getAverage();
  
  // Convert average raw ADC to pin voltage in Volts (calibrated ratio: 0.84876 mV/LSB)
  float pinVoltage = (avgRaw * 0.84876f) / 1000.0f;
  float voltage = pinVoltage * 5.663030f + 0.402918f; // Calibrated regression fit
  
  if (voltage >= 11.70f) {
    socRegion = "HIGH";
  } else if (voltage >= 11.10f) {
    socRegion = "MEDIUM";
  } else if (voltage >= 9.00f) {
    socRegion = "LOW";
  } else {
    socRegion = "CRITICAL";
  }
  // Print out value?
  // Serial.printf("[Battery] %.3f V | SOC: %s\n", voltage, socRegion);
  return voltage;
}

float readCPUTemperature() {
  float tsens_value = 0.0f;
  esp_err_t res = temp_sensor_read_celsius(&tsens_value);
  if (res == ESP_OK) {
    return tsens_value;
  }
  return -999.0f;
}

void adcTimerTask(void *pvParameters) {
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(40); // 40 ms = 25 Hz
  
  for (;;) {
    vTaskDelayUntil(&xLastWakeTime, xFrequency);
    
    // 1. Sample ADC values and push to buffers (local offline mode OR Node 0 master)
    #if (TIME_SYNC_MODE == 0 || NODE_ID == 0)
    #if (NODE_ID == 0)
    // On NODE 0, POT2_PIN is D9 (shared with MISO). Safe sample only when SPI CS is HIGH and SPI is inactive.
    if (digitalRead(LORA_NSS) == HIGH && loraSpiActiveCount == 0) {
      // Disconnect MISO from SPI and measure analog voltage
      analogSetPinAttenuation(POT2_PIN, ADC_11db);
      pot1Buffer.push(analogRead(POT2_PIN));
      
      // Re-route GPIO 8 (D9) back to SPI MISO input peripheral
      pinMode(POT2_PIN, INPUT);
      esp_rom_gpio_connect_in_signal(8, FSPIQ_IN_IDX, false);
    }
    
    // POT1_PIN is D5 (freed BCLK), completely unshared. Safe to read anytime.
    analogSetPinAttenuation(POT1_PIN, ADC_11db);
    pot2Buffer.push(analogRead(POT1_PIN));
    #else
    pot1Buffer.push(analogRead(POT1_PIN));
    pot2Buffer.push(analogRead(POT2_PIN));
    #endif
    #endif
    
    if (ampIsUnmuted) {
      analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
      vbatBuffer.push(analogRead(BATTERY_ADC_PIN));
    }
    
    // 2. Call getPotFrequency() and getPotVolume() to update smoothed variables
    #if (TIME_SYNC_MODE == 0)
    setTargetVolume_log(getPotVolume());
    #endif
    
    if (out) {
        out->SetVolumeGain( getTargetVolume_log() );
    }
    
    #if (TIME_SYNC_MODE == 0)
    if (0) {  
      // Use pot1 to set frequency
      toneFrequency = getPotFrequency();
    } else {
      // Use pot 1 to set DSP-mode  
      toneFrequency = 444.0f;
      // Calculate DSP mode based on Pot1
      float pot1_scaled = readPot1_scaled();
      const int N_MODES = 5;
      int mode = (int)(pot1_scaled * N_MODES) + 1;
      if (mode < 1) mode = 1;
      if (mode > N_MODES) mode = N_MODES;
      currentDspMode = mode;
    }
    #else
    toneFrequency = 444.0f;
    #endif
  }
}
