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

int getPot1_raw() {
  // Return pot1 raw ADC value (average of last 11 samples)
  // 12 bit resolution: Range 0 - 4095.
  return pot1Buffer.getAverage();
}
float getPot1_scaled() {
  // Return pot1 as float in range 0 .. 1
  return constrain( pot1Buffer.getAverage() / 4095.0f, 0.0f, 1.0f);
}
float getPot1_log() {
  // Return pot1 as float in range 0 .. 1, logarithmic scale
  return log10( getPot1_scaled() );
}
uint16_t getPot1_uint16() {
  // Return pot1 as uint16_t in range 0 .. 65535
  return pot1Buffer.getAverage() * 16;
}
uint8_t getPot1_uint8() {
  // Return pot1 as uint8_t in range 0 .. 255
  // Scale from 14 bits to 8 bits
  return (uint8_t)constrain(pot1Buffer.getAverage() / 16, 0, 255);
}

uint8_t getPot1_mode() {
  // Return a 'mode' 1..4 based on Pot1 position, 
    float pot1 = getPot1_scaled();
    const int N_MODES = 4;
    int mode = (int)(pot1 * N_MODES) + 1;
    if (mode < 1) mode = 1;
    if (mode > N_MODES) mode = N_MODES;
    return mode;
}
uint8_t getPot2_mode() {
  // Return a 'mode' 1..5 based on Pot2 position, 
    float pot2 = getPot2_scaled();
    const int N_MODES = 4;
    int mode = (int)(pot2 * N_MODES) + 1;
    if (mode < 1) mode = 1;
    if (mode > N_MODES) mode = N_MODES;
    return mode;
}

int getPot2_raw() {
  // Return pot2 raw ADC value (average of last 11 samples)
  return pot2Buffer.getAverage();
}
float getPot2_scaled() {
  // Return pot2 as float in range 0 .. 1
  return constrain( pot2Buffer.getAverage() / 4095.0f, 0.0f, 1.0f) ;
}
float getPot2_log() {
  // Return pot2 as float in range 0 .. 1, logarithmic scale
  return log10( getPot2_scaled() );
}
uint16_t getPot2_uint16() {
  // Return pot2 as uint16_t in range 0 .. 65535
  return pot2Buffer.getAverage() * 16;
}
uint8_t getPot2_uint8() {
  // Return pot2 as uint8_t in range 0 .. 255
  // Scale from 14 bits to 8 bits
  return (uint8_t)constrain(pot2Buffer.getAverage() / 16, 0, 255);
}

float getPot1_frequency() {
  // Return frequency from pot 1, in the range 30 Hz to 10 kHz, logarithmic scale.
  // Useful for sine generator or filter calibration purposes
  float pot1 = getPot1_log();
  // Map 0..1 to target frequency range
  float f_min = 30.0f;
  float f_max = 10000.0f;
  return pot1 * (f_max - f_min) + f_min;
}

float getPot1_volume() {
  // Read and constrain raw pot value (0-4095) for POT1 (wiper on D0)
  float pot1 = getPot1_log();
  // 5% deadband at the bottom of the pot rotation for mute
  const float mute_threshold = 0.05f;
  if (pot1 < mute_threshold) {
      return 0.0f;
  }
  
  // Map the remaining 95% of pot rotation [0.05, 1.0] to [0.0, 1.0] for the active log scale
  float z = (pot1 - mute_threshold) / (1.0f - mute_threshold);
  z = constrain(z, 0.0f, 1.0f);

  // Logarithmic volume scaling from VOLUME_LOG_MIN to VOLUME_LOG_MAX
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
    // Read battery voltage only when AMP is enabled, 
    //  since the enable pin is shared with the V+ voltage divider in the amp.
    analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
    vbatBuffer.push(analogRead(BATTERY_ADC_PIN));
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
  int r1_pot1 = analogRead(POT1_PIN);
  int r1_pot2 = analogRead(POT2_PIN);
  
  // 3. Enable internal pull-ups
  pinMode(POT1_PIN, INPUT_PULLUP);
  pinMode(POT2_PIN, INPUT_PULLUP);
  delay(2); // Wait for value to stabilize
  
  // Read second pass (with pull-up)
  int r2_pot1 = analogRead(POT1_PIN);
  int r2_pot2 = analogRead(POT2_PIN);
  
  // 4. Determine connection status for POT1 (D0)
  // Pot is connected if it is not grounded (both readings < 500) and not floating (r1 < 300 && r2 > 3800)
  if (r1_pot1 < 500 && r2_pot1 < 500) {
    pot1Connected = false;
  } else if (r1_pot1 < 300 && r2_pot1 > 3800) {
    pot1Connected = false;
  } else {
    pot1Connected = true;
  }
  
  // 5. Determine connection status for POT2 (D1)
  if (r1_pot2 < 500 && r2_pot2 < 500) {
    pot2Connected = false;
  } else if (r1_pot2 < 300 && r2_pot2 > 3800) {
    pot2Connected = false;
  } else {
    pot2Connected = true;
  }
  
  Serial.printf("[Detect] POT1 (D0): R1=%d, R2=%d -> %s\n", r1_pot1, r2_pot1, pot1Connected ? "CONNECTED" : "NOT DETECTED");
  Serial.printf("[Detect] POT2 (D1): R1=%d, R2=%d -> %s\n", r1_pot2, r2_pot2, pot2Connected ? "CONNECTED" : "NOT DETECTED");
  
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
    if (TimeSyncLoRa::radioMode == 0 || NODE_ID == NODE_A) {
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