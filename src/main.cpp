#include <Arduino.h>
#include <AudioGeneratorWAV.h>
#include <AudioGeneratorMP3.h>
#include <AudioFileSource.h>
#include <RadioLib.h>
#include "forest_protocol.h"
#include <driver/rtc_io.h>
#include <driver/temp_sensor.h>
#include <driver/i2s.h>
#include <WebServer.h>

// Modular Project Headers
#include "config.h"
#include "audio_output.h"
#include "fs_manager.h"
#include "ota.h"

// Target tone parameters (controlled via pots)
volatile float targetFrequency = 444.0f;  // # A1
volatile float targetVolume = 0.1f;
volatile bool ampIsUnmuted = false;

void muteAmplifier() {
    // For calibration: keep the amplifier enabled!
    pinMode(AMP_SD_PIN, INPUT);
    ampIsUnmuted = true;
}

void unmuteAmplifier() {
    pinMode(AMP_SD_PIN, INPUT);
    ampIsUnmuted = true;
}

// Endless Sine Source for playing 5-second test tones
class EndlessSineSource : public AudioFileSource {
public:
    EndlessSineSource() {
        pos = 0;
        uint32_t sample_per_sec = 44100;
        uint16_t channels = 1;
        uint16_t bits_per_sample = 16;
        uint32_t bytes_per_sec = sample_per_sec * channels * bits_per_sample / 8;
        uint32_t data_len = 0x7FFF0000; // Infinite length
        
        memcpy(wav_header.riff.chunk_id, "RIFF", 4);
        wav_header.riff.chunk_size = 4 + 8 + 16 + 8 + data_len;
        memcpy(wav_header.riff.format, "WAVE", 4);
        
        memcpy(wav_header.format.chunk_id, "fmt ", 4);
        wav_header.format.chunk_size = 16;
        wav_header.format.format_tag = 1; // PCM
        wav_header.format.channels = channels;
        wav_header.format.sample_per_sec = sample_per_sec;
        wav_header.format.avg_bytes_per_sec = bytes_per_sec;
        wav_header.format.block_align = channels * bits_per_sample / 8;
        wav_header.format.bits_per_sample = bits_per_sample;
        
        memcpy(wav_header.data.chunk_id, "data", 4);
        wav_header.data.chunk_size = data_len;
    }
    
    virtual ~EndlessSineSource() override {}
    
    virtual uint32_t read(void* data, uint32_t len) override {
        uint8_t* d = reinterpret_cast<uint8_t*>(data);
        uint32_t i = 0;
        
        while (i < len) {
            uint32_t p = pos + i;
            if (p < 44) {
                d[i] = wav_header.bytes[p];
                i += 1;
            } else {
                if (i + 1 < len) {
                    int16_t* sampleOut = reinterpret_cast<int16_t*>(d + i);
                    
                    float phaseStep = (2.0f * PI * targetFrequency) / 44100.0f;
                    phase += phaseStep;
                    if (phase >= 2.0f * PI) {
                        phase -= 2.0f * PI;
                    }
                    
                    float raw_val = sinf(phase);
                    float val = raw_val * targetVolume * 32767.0f;
                    
                    *sampleOut = (int16_t)constrain(roundf(val), -32768, 32767);
                    i += 2;
                } else {
                    d[i] = 0;
                    i += 1;
                }
            }
        }
        pos += i;
        return i;
    }
    
    virtual bool seek(int32_t pos, int dir) override { return false; }
    virtual bool close() override { pos = 0; return true; }
    virtual bool isOpen() override { return true; }
    virtual uint32_t getSize() override { return 0x7FFFFFFF; }
    virtual uint32_t getPos() override { return pos; }
    
private:
    float phase = 0.0f;
    uint32_t pos = 0;
    
    union WavHeader {
        struct {
            struct {
                char chunk_id[4];
                uint32_t chunk_size;
                char format[4];
            } riff;
            struct {
                char chunk_id[4];
                uint32_t chunk_size;
                uint16_t format_tag;
                uint16_t channels;
                uint32_t sample_per_sec;
                uint32_t avg_bytes_per_sec;
                uint16_t block_align;
                uint16_t bits_per_sample;
            } format;
            struct {
                char chunk_id[4];
                uint32_t chunk_size;
            } data;
        };
        uint8_t bytes[44];
    } wav_header;
};

// DSP Mode state
volatile int currentDspMode = 1;

// Audio decoder & output pointers
AudioGeneratorMP3 *mp3 = nullptr;
FilteredAudioOutputI2S *out = nullptr;

// Test Tone components
AudioGeneratorWAV *wavGen = nullptr;
EndlessSineSource *sineSource = nullptr;

// ADC Ring Buffer and Smoothing variables
struct AdcRingBuffer {
  volatile uint16_t buffer[5] = {0};
  volatile int head = 0;
  volatile int count = 0;
  
  void push(uint16_t val) {
    buffer[head] = val;
    head = (head + 1) % 5;
    if (count < 5) count++;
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

AdcRingBuffer pot1Buffer;
AdcRingBuffer pot2Buffer;
AdcRingBuffer vbatBuffer;

// Potentiometer tracking variables
float smoothedFreqX = 0.0f;
float smoothedVolY = 0.0f;
const float emaAlpha = 0.02f; // Smooth out ADC noise

float readPot1_raw() {
  return pot1Buffer.getAverage();
}

float readPot2_raw() {
  return pot2Buffer.getAverage();
}

float getPotFrequency() {
  float raw = readPot1_raw();
  float x = raw / 4095.0f;
  smoothedFreqX = (emaAlpha * x) + ((1.0f - emaAlpha) * smoothedFreqX);
  return smoothedFreqX;
}

float getPotVolume() {
  float raw = readPot2_raw();
  float y = raw / 4095.0f;
  smoothedVolY = (emaAlpha * y) + ((1.0f - emaAlpha) * smoothedVolY);
  if (smoothedVolY < 0.01f) {
      targetVolume = 0.0f; // Mute
  } else {
      float z = (smoothedVolY - 0.01f) / 0.99f;
      targetVolume = 0.01f * powf(50.0f, z);
  }
  return targetVolume;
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
  Serial.printf("[Battery] %.3f V | SOC: %s\n", 
                voltage, socRegion);
  return voltage;
}



#include "soc/i2s_struct.h"
#include "soc/i2s_reg.h"

void printI2SRegisters() {
    Serial.println("\n--- [I2S HARDWARE REGISTERS] ---");
    Serial.printf("  I2S0 TX_CONF:     0x%08X\n", I2S0.tx_conf.val);
    Serial.printf("  I2S0 TX_CONF1:    0x%08X\n", I2S0.tx_conf1.val);
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(4, 4, 0)
    Serial.printf("  I2S0 TX_TDM_CTRL: 0x%08X\n", I2S0.tx_tdm_ctrl.val);
#endif
    Serial.println("--------------------------------\n");
}

uint32_t playStartTime = 0;

void playTestTone() {
    if (mp3 && mp3->isRunning()) {
        mp3->stop();
    }
    if (wavGen && wavGen->isRunning()) {
        wavGen->stop();
    }
    
    if (!sineSource) {
        sineSource = new EndlessSineSource();
    }
    if (!wavGen) {
        wavGen = new AudioGeneratorWAV();
    }
    
    unmuteAmplifier();
    delay(15);
    
    Serial.println("[Playback] Starting continuous sine wave generator...");
    playStartTime = millis();
    out->SetVolume(1.0f); // Force unity gain
    wavGen->begin(sineSource, (AudioOutput*)out);
    delay(50);
    printI2SRegisters();
}

// SX1262 LoRa module connections
SX1262 radio = new Module(41, 39, 42, 40);

// WiFi WebServer instance
WebServer server(80);

// Forward declarations
void goToSleep();
float readVbat();
float readCPUTemperature();

// Read CPU Temperature
float readCPUTemperature() {
  float tsens_value = 0.0f;
  esp_err_t res = temp_sensor_read_celsius(&tsens_value);
  if (res == ESP_OK) {
    return tsens_value;
  }
  return -999.0f;
}

// Low-priority 3 Hz background task for sampling analog pins
void adcTimerTask(void *pvParameters) {
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(333); // 333 ms = 3 Hz
  
  for (;;) {
    vTaskDelayUntil(&xLastWakeTime, xFrequency);
    
    // 1. Sample ADC values and push to buffers
    pot1Buffer.push(analogRead(POT_DSP_PIN));
    pot2Buffer.push(analogRead(POT_VOL_PIN));
    
    if (ampIsUnmuted) {
      analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
      vbatBuffer.push(analogRead(BATTERY_ADC_PIN));
    }
    
    // 2. Call getFrequency() and getAmplitude() to update smoothed variables
    float freq = getPotFrequency();
    float targetVolume = getPotVolume();
    
    if (out) {
        out->SetVolumeGain(targetVolume);
    }
    
    int mode = (int)(freq * 4.0f) + 1;
    if (mode < 1) mode = 1;
    if (mode > 4) mode = 4;
    currentDspMode = mode;
  }
}


// Deep sleep transition helper
void goToSleep() {
  Serial.println("[Power] Transitioning to Deep Sleep...");
  
  muteAmplifier();
  digitalWrite(LED_PIN, LOW);
  
  gpio_hold_en(GPIO_NUM_3); // D2 / GPIO 3
  gpio_deep_sleep_hold_en();
  
  radio.sleep();

  esp_sleep_enable_timer_wakeup(PLAY_INTERVAL * 1000ULL);
  
  rtc_gpio_init(GPIO_NUM_4);
  rtc_gpio_set_direction(GPIO_NUM_4, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en(GPIO_NUM_4);
  rtc_gpio_pulldown_dis(GPIO_NUM_4);
  
  esp_sleep_enable_ext1_wakeup(1ULL << GPIO_NUM_4, ESP_EXT1_WAKEUP_ANY_LOW);

  Serial.println("Pin States right before sleep (1=HIGH, 0=LOW):");
  Serial.print("  D0 (GPIO 1 / POT_VOL_PIN):     "); Serial.println(digitalRead(D0));
  Serial.print("  D1 (GPIO 2 / POT_DSP_PIN):     "); Serial.println(digitalRead(D1));
  Serial.print("  D2 (GPIO 3 / AMP_SD_ADC):      "); Serial.println(digitalRead(AMP_SD_PIN));
  Serial.print("  D3 (GPIO 4 / BUTTON_PIN):      "); Serial.println(digitalRead(BUTTON_PIN));
  Serial.print("  D4 (GPIO 5 / I2S_BCLK):        "); Serial.println(digitalRead(D4));
  Serial.print("  D5 (GPIO 6 / LED_PIN):         "); Serial.println(digitalRead(LED_PIN));
  Serial.print("  D6 (GPIO 43 / I2S_DOUT):       "); Serial.println(digitalRead(D6));
  Serial.print("  D7 (GPIO 44 / I2S_LRCK):       "); Serial.println(digitalRead(D7));
  Serial.print("  D8 (GPIO 7 / LORA_SCK):        "); Serial.println(digitalRead(D8));
  Serial.print("  D9 (GPIO 8 / LORA_MISO):       "); Serial.println(digitalRead(D9));
  Serial.print("  D10 (GPIO 9 / LORA_MOSI):      "); Serial.println(digitalRead(D10));
  
  Serial.println("[Power] Deep Sleep active. Goodnight. Waiting 5s before shutting down USB...");
  Serial.flush();
  delay(5000);
  
  esp_deep_sleep_start();
}

// Non-blocking button tracking state
uint32_t lastDebounceTime = 0;
bool lastRawState = HIGH;
bool debouncedState = HIGH;

uint32_t buttonPressTime = 0;
bool buttonLastState = HIGH;
bool buttonHeldChecked = false;

uint32_t lastClickTime = 0;
int buttonClickCount = 0;
bool clickTimerActive = false;

void handleButton() {
  bool rawState = digitalRead(BUTTON_PIN);
  
  if (rawState != lastRawState) {
    lastDebounceTime = millis();
  }
  lastRawState = rawState;
  
  if ((millis() - lastDebounceTime) >= 100) {
    if (rawState != debouncedState) {
      debouncedState = rawState;
      
      if (debouncedState == LOW) {
        buttonPressTime = millis();
        buttonHeldChecked = false;
      } else {
        uint32_t holdDuration = millis() - buttonPressTime;
        if (holdDuration < 3000) {
          buttonClickCount++;
          lastClickTime = millis();
          clickTimerActive = true;
        }
      }
    }
  }
  
  if (debouncedState == LOW && !buttonHeldChecked) {
    if ((millis() - buttonPressTime) >= 3000) {
      buttonHeldChecked = true;
      Serial.println("[Button] Long press detected! Entering OTA Mode.");
      
      for (int i = 0; i < 8; i++) {
        digitalWrite(LED_PIN, HIGH);
        delay(80);
        digitalWrite(LED_PIN, LOW);
        delay(80);
      }
      enterOTAMode();
    }
  }
  
  if (clickTimerActive && (millis() - lastClickTime >= 400)) {
    if (buttonClickCount == 1) {
      Serial.println("[Button] Single-press detected! Playing test tone...");
      playTestTone();
    } else if (buttonClickCount >= 5) {
      Serial.println("[Button] Rapid 5-click toggle detected! Resetting ESP32...");
      for (int i = 0; i < 6; i++) {
        digitalWrite(LED_PIN, HIGH);
        delay(50);
        digitalWrite(LED_PIN, LOW);
        delay(50);
      }
      ESP.restart();
    }
    
    buttonClickCount = 0;
    clickTimerActive = false;
  }
}

void checkOtaAndResetTriggers() {
  esp_sleep_wakeup_cause_t wakeup_cause = esp_sleep_get_wakeup_cause();
  delay(500);
  
  Serial.println("\n--- [DIAGNOSTIC BOOT REPORT] ---");
  Serial.print("Wakeup Cause: ");
  switch (wakeup_cause) {
    case ESP_SLEEP_WAKEUP_UNDEFINED: Serial.println("UNDEFINED (Power-on Reset / Crash)"); break;
    case ESP_SLEEP_WAKEUP_ALL: Serial.println("ALL"); break;
    case ESP_SLEEP_WAKEUP_EXT0: Serial.println("EXT0"); break;
    case ESP_SLEEP_WAKEUP_EXT1: Serial.println("EXT1 (Button Wakeup)"); break;
    case ESP_SLEEP_WAKEUP_TIMER: Serial.println("TIMER (60s Sleep)"); break;
    case ESP_SLEEP_WAKEUP_TOUCHPAD: Serial.println("TOUCHPAD"); break;
    case ESP_SLEEP_WAKEUP_ULP: Serial.println("ULP"); break;
    case ESP_SLEEP_WAKEUP_GPIO: Serial.println("GPIO"); break;
    case ESP_SLEEP_WAKEUP_UART: Serial.println("UART"); break;
    default: Serial.println(wakeup_cause); break;
  }
  
  Serial.println("Pin States (HIGH=1, LOW=0):");
  Serial.print("  D0 (GPIO 1 / POT_VOL_PIN):     "); Serial.println(digitalRead(D0));
  Serial.print("  D1 (GPIO 2 / POT_DSP_PIN):     "); Serial.println(digitalRead(D1));
  Serial.print("  D2 (GPIO 3 / AMP_SD_ADC):      "); Serial.println(digitalRead(AMP_SD_PIN));
  Serial.print("  D3 (GPIO 4 / BUTTON_PIN):      "); Serial.println(digitalRead(BUTTON_PIN));
  Serial.print("  D4 (GPIO 5 / I2S_BCLK):        "); Serial.println(digitalRead(D4));
  Serial.print("  D5 (GPIO 6 / LED_PIN):         "); Serial.println(digitalRead(LED_PIN));
  Serial.print("  D6 (GPIO 43 / I2S_DOUT):       "); Serial.println(digitalRead(D6));
  Serial.print("  D7 (GPIO 44 / I2S_LRCK):       "); Serial.println(digitalRead(D7));
  Serial.print("  D8 (GPIO 7 / LORA_SCK):        "); Serial.println(digitalRead(D8));
  Serial.print("  D9 (GPIO 8 / LORA_MISO):       "); Serial.println(digitalRead(D9));
  Serial.print("  D10 (GPIO 9 / LORA_MOSI):      "); Serial.println(digitalRead(D10));
  Serial.println("--------------------------------\n");
  Serial.flush();
  
  bool buttonState = (digitalRead(BUTTON_PIN) == LOW);
  
  if (wakeup_cause == ESP_SLEEP_WAKEUP_EXT0 || wakeup_cause == ESP_SLEEP_WAKEUP_EXT1 || buttonState) {
    Serial.println("[Button] Boot/Wakeup triggered by Button.");
    playRandomSound();
  } else {
    Serial.println("[System] Timer wakeup. Triggering playback...");
    playRandomSound();
  }
}

void setup() {
  Serial.begin(115200);
  
  Serial.println("\n=========================================");
  Serial.println("forestChirp Node - Active Power-Managed Firmware");
  Serial.println("=========================================");
  Serial.println("[Test Mode] Initialized. Mode 1 (No filters, no dithering) active.");

  temp_sensor_config_t temp_sensor_config = TSENS_CONFIG_DEFAULT();
  temp_sensor_config.dac_offset = TSENS_DAC_L2; // range: -10C to 80C
  if (temp_sensor_set_config(temp_sensor_config) == ESP_OK) {
    if (temp_sensor_start() == ESP_OK) {
      Serial.println("[TempSensor] On-board CPU temperature sensor enabled successfully.");
    } else {
      Serial.println("[TempSensor] Failed to start temperature sensor.");
    }
  } else {
    Serial.println("[TempSensor] Failed to configure temperature sensor.");
  }

  randomSeed(esp_random());

  gpio_hold_dis(GPIO_NUM_3); // D2 / GPIO 3
  rtc_gpio_deinit(GPIO_NUM_4); // D3 / GPIO 4

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Serial.println("[LoRa] SX1262 LoRa module disabled. D8/D9/D10 pins freed.");

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  buttonLastState = digitalRead(BUTTON_PIN);
  lastRawState = buttonLastState;
  debouncedState = buttonLastState;
  if (buttonLastState == LOW) {
    buttonPressTime = millis();
  }

  unmuteAmplifier();

  // Mount LittleFS filesystem
  initFileSystem();
  
  // Scan sounds in storage
  scanSoundFiles();

  // Setup I2S Audio Pipeline
  audioLogger = &Serial;
  out = new FilteredAudioOutputI2S();
  out->SetVolumeGain(targetVolume);
  out->SetPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  mp3 = new AudioGeneratorMP3();

  checkOtaAndResetTriggers();
  
  pinMode(POT_DSP_PIN, INPUT);
  pinMode(POT_VOL_PIN, INPUT);
  
  // Populate initial readings to fill the ring buffers immediately
  for (int i = 0; i < 5; i++) {
    pot1Buffer.push(analogRead(POT_DSP_PIN));
    pot2Buffer.push(analogRead(POT_VOL_PIN));
    if (ampIsUnmuted) {
      analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
      vbatBuffer.push(analogRead(BATTERY_ADC_PIN));
    }
    delay(2);
  }
  
  // Start the low-priority 10 Hz background ADC task on Core 1
  xTaskCreatePinnedToCore(adcTimerTask, "adcTask", 4096, NULL, 1, NULL, 1);
}

unsigned long lastPlaybackTime = 0;

void loop() {
  if (otaModeActive) {
    handleOTAServer();
    checkOtaTimeout();
    return;
  }

  handleButton();

  if (wavGen && wavGen->isRunning()) {
    if (millis() - playStartTime > 5000) {
      Serial.println("[Playback] Test tone finished (5 second limit reached).");
      wavGen->stop();
      muteAmplifier();
      digitalWrite(LED_PIN, LOW);
    } else if (!wavGen->loop()) {
      Serial.println("[Playback] Test tone finished.");
      wavGen->stop();
      muteAmplifier();
      digitalWrite(LED_PIN, LOW);
    }
  }

  if (mp3 && mp3->isRunning()) {
    if (!mp3->loop()) {
      Serial.println("[Playback] Decoder finished. Flushing I2S with silence before shutdown...");
      
      muteAmplifier();
      
      int16_t silentSample[2] = {0, 0};
      for (int i = 0; i < 5000; i++) {
        out->ConsumeSample(silentSample);
      }
      
      mp3->stop();
      digitalWrite(LED_PIN, LOW);
      float endTemp = readCPUTemperature();
      Serial.print("[Playback] Finished playing. Duration: ");
      Serial.print(millis() - playStartTime);
      if (endTemp > -200.0f) {
        Serial.printf(" ms | CPU Temp: %.0f C\n", endTemp);
      } else {
        Serial.println(" ms");
      }
      
      lastPlaybackTime = millis();
    }
  }



  static unsigned long lastDebugPrint = 0;
  if (millis() - lastDebugPrint > 1000) {
    lastDebugPrint = millis();
    float curTemp = readCPUTemperature();
    Serial.printf("[System] DSP Mode: %d | Volume Gain: %.4f | Bat: %.2f V | CPU: %.0f C\n",
                  currentDspMode, targetVolume, readVbat(), curTemp);
  }
}
