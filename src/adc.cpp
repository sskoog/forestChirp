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

int pot1_r1 = 0;
int pot1_r2 = 0;
int pot2_r1 = 0;
int pot2_r2 = 0;

// Define ring buffers (digital filter backbones) for all three ADC measurements.
AdcRingBuffer pot1Buffer;
AdcRingBuffer pot2Buffer;
AdcRingBuffer vbatBuffer;

int getPot_raw(int potNo) {
  if (potNo == 1) return pot1Buffer.getAverage();
  if (potNo == 2) return pot2Buffer.getAverage();
  return 0;
}

uint8_t getPot_uint8(int potNo) {
  if (potNo == 1) return (uint8_t)constrain(pot1Buffer.getAverage() / 16, 0, 255);
  if (potNo == 2) return (uint8_t)constrain(pot2Buffer.getAverage() / 16, 0, 255);
  return 0;
}

uint16_t getPot_uint16(int potNo) {
  if (potNo == 1) return pot1Buffer.getAverage() * 16;
  if (potNo == 2) return pot2Buffer.getAverage() * 16;
  return 0;
}

float getPot_scaled(int potNo) {
  if (potNo == 1) return constrain(pot1Buffer.getAverage() / 4095.0f, 0.0f, 1.0f);
  if (potNo == 2) return constrain(pot2Buffer.getAverage() / 4095.0f, 0.0f, 1.0f);
  return 0.0f;
}

float getPot_pct(int potNo) {
  return getPot_scaled(potNo) * 100.0f;
}

float getPot_log(int potNo) {
  return log10(getPot_scaled(potNo));
}


uint8_t getPot_mode(int potNo) {
  float pot = getPot_scaled(potNo);
  const int N_MODES = 4;
  int mode = (int)(pot * N_MODES) + 1;
  if (mode < 1) mode = 1;
  if (mode > N_MODES) mode = N_MODES;
  return mode;
}

float getPot_frequency(int potNo) {
  float pot = getPot_log(potNo);
  float f_min = 30.0f;
  float f_max = 10000.0f;
  return pot * (f_max - f_min) + f_min;
}

float getPot_volume(int potNo) {
  float pot = getPot_log(potNo);
  const float mute_threshold = 0.05f;
  if (pot < mute_threshold) {
    return 0.0f;
  }
  float z = (pot - mute_threshold) / (1.0f - mute_threshold);
  z = constrain(z, 0.0f, 1.0f);
  float vol = VOLUME_LOG_MIN * powf(VOLUME_LOG_MAX / VOLUME_LOG_MIN, z);
  return constrain(vol, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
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
  // Main task to read and process ADC measurements  
  // Run this as a periodic task or in tightly controlled main loop at 10-100 Hz.
  if (TimeSyncLoRa::radioMode <= 0 || NODE_ID == NODE_A) {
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
    // Read battery voltage only when AMP is enabled, 
    //  since the enable pin is shared with the V+ voltage divider in the amp.
    analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
    vbatBuffer.push(analogRead(BATTERY_ADC_PIN));
    // Restore output drive to avoid amplifier shutdown on battery-less nodes
    pinMode(AMP_SD_PIN, OUTPUT);
    if (getVbat() >= 2.0f) {
        digitalWrite(AMP_SD_PIN, HIGH);
    } else {
        digitalWrite(AMP_SD_PIN, LOW);
    }
  }
  
}



void detect_potentiometers() {
  // 1. Configure D6 (EXT_LED_PIN) and D7 (EXT_BUTTON_PIN) as outputs and drive them LOW
  // to act as grounds for button/LED if D0/D1 are used as virtual grounds.
  pinMode(EXT_LED_PIN, OUTPUT);
  digitalWrite(EXT_LED_PIN, LOW);
  pinMode(EXT_BUTTON_PIN, OUTPUT);
  digitalWrite(EXT_BUTTON_PIN, LOW);
  
  // 2. Configure POT1_PIN (D0) and POT2_PIN (D1) as inputs with no pull-up
  pinMode(POT1_PIN, INPUT);
  pinMode(POT2_PIN, INPUT);
  delay(10); // Settle voltages
  
  // Read first pass (no pull-up)
  pot1_r1 = analogRead(POT1_PIN);
  pot2_r1 = analogRead(POT2_PIN);
  
  // 3. Enable internal pull-ups
  pinMode(POT1_PIN, INPUT_PULLUP);
  pinMode(POT2_PIN, INPUT_PULLUP);
  delay(2); // Wait for value to stabilize
  
  // Read second pass (with pull-up)
  pot1_r2 = analogRead(POT1_PIN);
  pot2_r2 = analogRead(POT2_PIN);
  
  // 4. Determine connection status for POT1 (D0)
  // Pot is connected if it is not grounded (both readings < 500) and not floating (r1 < 300 && r2 > 3800)
  if (pot1_r1 < 500 && pot1_r2 < 500) {
    pot1Connected = false;
  } else if (pot1_r1 < 300 && pot1_r2 > 3800) {
    pot1Connected = false;
  } else {
    pot1Connected = true;
  }
  
  // 5. Determine connection status for POT2 (D1)
  if (pot2_r1 < 500 && pot2_r2 < 500) {
    pot2Connected = false;
  } else if (pot2_r1 < 300 && pot2_r2 > 3800) {
    pot2Connected = false;
  } else {
    pot2Connected = true;
  }
  
  // 6. Finalize pin modes and hold state for low-power sleep
  if (TimeSyncLoRa::radioMode != 0) {
    // In LoRa sync mode, D0 and D1 are reserved for LoRa DIO1 and BUSY.
    // We must configure them as inputs to let the SX1262 drive them.
    pinMode(POT1_PIN, INPUT);
    gpio_hold_dis((gpio_num_t)POT1_PIN);
    pinMode(POT2_PIN, INPUT);
    gpio_hold_dis((gpio_num_t)POT2_PIN);
  } else {
    if (pot1Connected) {
      pinMode(POT1_PIN, INPUT);
      gpio_hold_dis((gpio_num_t)POT1_PIN);
    } else {
      pinMode(POT1_PIN, OUTPUT);
      digitalWrite(POT1_PIN, LOW);
      gpio_hold_en((gpio_num_t)POT1_PIN);
    }
    
    if (pot2Connected) {
      pinMode(POT2_PIN, INPUT);
      gpio_hold_dis((gpio_num_t)POT2_PIN);
    } else {
      pinMode(POT2_PIN, OUTPUT);
      digitalWrite(POT2_PIN, LOW);
      gpio_hold_en((gpio_num_t)POT2_PIN);
    }
  }
  
  // 7. Restore D6 and D7 to default states
  pinMode(EXT_BUTTON_PIN, INPUT_PULLUP);
  pinMode(EXT_LED_PIN, OUTPUT);
  digitalWrite(EXT_LED_PIN, LOW);
}

void initAdcReadings() {
  // Populate initial readings to fill the ring buffers immediately
  for (int i = 0; i < ADC_RINGBUFFER_SIZE; i++) {
    if (TimeSyncLoRa::radioMode <= 0 || NODE_ID == NODE_A) {
      if (pot1Connected) {
        analogSetPinAttenuation(POT1_PIN, ADC_11db);
        delay(1);
        pot1Buffer.push(analogRead(POT1_PIN));
      } else {
        pot1Buffer.push(2048);
      }
      
      if (pot2Connected) {
        analogSetPinAttenuation(POT2_PIN, ADC_11db);
        delay(1);
        pot2Buffer.push(analogRead(POT2_PIN));
      } else {
        pot2Buffer.push(2048);
      }
    } else {
      pot1Buffer.push(2048); // Dummy middle value
      pot2Buffer.push(2048); // Dummy middle value
    }
    if (!ampIsMuted) {
      analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
      delay(1);
      vbatBuffer.push(analogRead(BATTERY_ADC_PIN));
    }
    delay(1);
  }
}