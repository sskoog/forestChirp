#include "adc.h"
#include "config.h"
#include "audio_output.h"
#include "time_sync_lora.h"
#include <driver/temp_sensor.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
#include <SPI.h>

extern volatile int loraSpiActiveCount;

// External variables defined in main.cpp
extern volatile bool ampIsMuted;
extern FilteredAudioOutputI2S *out;
extern float getTargetVolume_log();
extern void setTargetVolume_log(float vol);
extern volatile float toneFrequency;
extern volatile int currentDspMode;
extern volatile int16_t activeDqsDegrees;
extern volatile int16_t activeDfsFreqMh;
#include "time_sync_lora.h"
extern TimeSyncLoRa::NodeConfig targetNodeConfigs[5];
extern bool pot1Connected;
extern bool pot2Connected;

// Define ring buffers (digital filter backbones) for all three ADC measurements.
AdcRingBuffer pot1Buffer;
AdcRingBuffer pot2Buffer;
AdcRingBuffer vbatBuffer;

int readPot1_raw() {
  // Return pot1 raw ADC value (average of last 11 samples)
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
uint8_t readPot1_uint8() {
  // Return pot1 as uint8_t in range 0 .. 255
  // Scale from 14 bits to 8 bits
  return (uint8_t)constrain(pot1Buffer.getAverage() / 16, 0, 255);
}

int readPot2_raw() {
  // Return pot2 raw ADC value (average of last 11 samples)
  return pot2Buffer.getAverage();
}
float readPot2_scaled() {
  // Return pot2 as float in range 0 .. 1
  return readPot2_raw() / 4095.0f;
}
float getPot1_scaled() {
  return readPot1_scaled();
}
float getPot2_scaled() {
  return readPot2_scaled();
}
uint16_t readPot2_uint16() {
  // Return pot2 as uint16_t in range 0 .. 65535
  return pot2Buffer.getAverage() * 16;
}
uint8_t readPot2_uint8() {
  // Return pot2 as uint8_t in range 0 .. 255
  // Scale from 14 bits to 8 bits
  return (uint8_t)constrain(pot2Buffer.getAverage() / 16, 0, 255);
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
  // Read and constrain raw pot value (0-4095) for POT1 (wiper on D0)
  float raw = constrain((float)readPot1_raw(), 0.0f, 4095.0f);
  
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
  
  // Logarithmic volume scaling from VOLUME_LOG_MIN to VOLUME_LOG_MAX
  float y_out = VOLUME_LOG_MIN * powf(VOLUME_LOG_MAX / VOLUME_LOG_MIN, z);
  
  return constrain(y_out, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
}

float getVbat() {
  // Calculate battery voltage and return as float in Volts.
  // Get the average of the raw ADC values from ring buffer
  float avgRaw = vbatBuffer.getAverage();
  // Convert average raw ADC to pin voltage in Volts (calibrated ratio: 0.84876 mV/LSB)
  float pinVoltage = (avgRaw * 0.84876f) / 1000.0f;
  float voltage = pinVoltage * 5.663030f + 0.402918f; // Calibrated regression fit
  return voltage;
}


const char* getBatteryChargeLevel() {
  // Return a string representing the battery charge level.
  // This is a rough estimation assuming we are reading the open-circuit voltage of the batteries,
  //   which is fair enough as long as the battery load is small.
  const char* socRegion = "ERROR";
  float vbat = getVbat();
  if (vbat > BATTERY_MAX_VOLTAGE) {
    socRegion = "ERROR";
  } else if (vbat >= BATTERY_HIGH_SOC_VOLTAGE) {
    socRegion = "HIGH";
  } else if (vbat >= BATTERY_LOW_SOC_VOLTAGE) {
    socRegion = "MEDIUM";
  } else if (vbat >= BATTERY_MIN_VOLTAGE) {
    socRegion = "LOW";
  } else {
    socRegion = "ERROR";
  }
  return socRegion;
}

float readCPUTemperature() {
  float tsens_value = 0.0f;
  esp_err_t res = temp_sensor_read_celsius(&tsens_value);
  if (res == ESP_OK) {
    return tsens_value;
  }
  return -999.0f;
}

void updateAdcReadings() {
    if (TimeSyncLoRa::radioMode == 0 || NODE_ID == NODE_A) {
    // Potentiometer inputs are unshared, safe to read anytime
    if (pot1Connected) {
      analogSetPinAttenuation(POT1_PIN, ADC_11db);
      pot1Buffer.push(analogRead(POT1_PIN));
    }
    if (pot2Connected) {
      analogSetPinAttenuation(POT2_PIN, ADC_11db);
      pot2Buffer.push(analogRead(POT2_PIN));
    }
    }
    
    if (!ampIsMuted) {
      analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
      vbatBuffer.push(analogRead(BATTERY_ADC_PIN));
    }
    
    // 2. Call getPotFrequency() and getPotVolume() to update smoothed variables
    if (TimeSyncLoRa::radioMode == 0 || NODE_ID == NODE_A) {
    if (pot1Connected) {
      float p1 = getPot1_scaled();
      int16_t dqs = (int16_t)roundf(p1 * 360.0f);
      dqs = constrain(dqs, 0, 360);
      targetNodeConfigs[NODE_A].dqs_degrees = dqs;
      activeDqsDegrees = dqs;
    }
    if (pot2Connected) {
      float p2 = getPot2_scaled();
      int16_t dfs = (int16_t)roundf(p2 * 2000.0f);
      dfs = constrain(dfs, 0, 2000);
      targetNodeConfigs[NODE_A].dfs_freq_mH = dfs;
      activeDfsFreqMh = dfs;
    }
    }
    
    if (out) {
        out->SetVolumeGain( getTargetVolume_log() );
    }
    
    if (TimeSyncLoRa::radioMode == 0) {
    if (0) {  
      // Use pot1 to set frequency
      if (pot1Connected) {
        toneFrequency = getPotFrequency();
      }
    } else {
      // Use pot 1 to set DSP-mode  
      toneFrequency = 444.0f;
      if (pot1Connected) {
        // Calculate DSP mode based on Pot1
        float pot1_scaled = readPot1_scaled();
        const int N_MODES = 5;
        int mode = (int)(pot1_scaled * N_MODES) + 1;
        if (mode < 1) mode = 1;
        if (mode > N_MODES) mode = N_MODES;
        currentDspMode = mode;
      }
    }
    } else {
    toneFrequency = 444.0f;
    }
}
