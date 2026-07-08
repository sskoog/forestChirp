// ForestChirp main code
// Borderland art project 2026
// Stefan Skoog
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
#include "adc.h"
#include "leds_buttons.h"

#if (TIME_SYNC_MODE == 1)
#include "time_sync_lora.h"
#elif (TIME_SYNC_MODE == 2)
#include "time_sync_espnow.h"
#endif

// Target tone parameters (controlled via pots)
volatile float toneFrequency = 444.0f;  // # A1
volatile float targetVolume = VOLUME_DEFAULT;
volatile bool ampIsUnmuted = false;

// Getter and Setter functions for volume management
float getTargetVolume_log() {
    if (targetVolume < VOLUME_LOG_MIN) {
        return 0.0f;
    }
    return constrain(targetVolume, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
}

int getTargetVolume_pct() {
    if (targetVolume < VOLUME_LOG_MIN) {
        return 0;
    }
    float vol = constrain(targetVolume, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
    float z = logf(vol / VOLUME_LOG_MIN) / logf(VOLUME_LOG_MAX / VOLUME_LOG_MIN);
    int pct = (int)roundf(z * 99.0f + 1.0f);
    return constrain(pct, 0, 100);
}

void setTargetVolume_log(float vol) {
    if (vol < VOLUME_LOG_MIN) {
        targetVolume = 0.0f;
    } else {
        targetVolume = constrain(vol, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
    }
}

void setTargetVolume_pct(int pct) {
    pct = constrain(pct, 0, 100);
    if (pct <= 0) {
        targetVolume = 0.0f;
    } else {
        float z = (pct - 1) / 99.0f;
        float y_out = VOLUME_LOG_MIN * powf(VOLUME_LOG_MAX / VOLUME_LOG_MIN, z);
        targetVolume = constrain(y_out, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
    }
}

void muteAmplifier() {
    pinMode(AMP_SD_PIN, OUTPUT);
    digitalWrite(AMP_SD_PIN, LOW);
    ampIsUnmuted = false;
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
        // Cast the generic buffer pointer to a byte array for byte-wise alignment tracking
        uint8_t* d = reinterpret_cast<uint8_t*>(data);
        uint32_t i = 0;
        
        while (i < len) {
            // Calculate absolute position inside the synthetic WAV stream
            uint32_t p = pos + i;
            if (p < 44) {
                // Return standard 44-byte WAV header bytes if still within header bounds
                d[i] = wav_header.bytes[p];
                i += 1;
            } else {
                if (i + 1 < len) {
                    // Cast output destination to a 16-bit signed integer sample pointer (mono)
                    int16_t* sampleOut = reinterpret_cast<int16_t*>(d + i);
                    
                    // Compute phase increment step for 44.1 kHz sampling rate
                    float phaseStep = (2.0f * PI * toneFrequency) / 44100.0f;
                    phase += phaseStep;
                    // Keep phase bound within [0, 2*PI] to maintain float accuracy
                    if (phase >= 2.0f * PI) {
                        phase -= 2.0f * PI;
                    }
                    
                    // Generate raw float sine wave and scale to volume 0.2 of the int16 range
                    float raw_sine = sinf(phase) * 32767.0f * 0.2;
                    
                    // Round, clamp to 16-bit signed integer limits to prevent overflow, and write
                    *sampleOut = (int16_t)constrain(roundf(raw_sine), -32768, 32767);
                    // Move index forward by 2 bytes (size of int16_t sample)
                    i += 2;
                } else {
                    // Pad with zero if buffer space left is only 1 byte (insufficient for full 16-bit sample)
                    d[i] = 0;
                    i += 1;
                }
            }
        }
        // Accumulate absolute pointer position in stream
        pos += i;
        // Return total bytes written to the buffer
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
volatile int currentDspMode = (TIME_SYNC_MODE == 0) ? 1 : 3; // Default to Mode 3 (1st-order HP filter) in sync mode

// Audio decoder & output pointers
AudioGeneratorMP3 *mp3 = nullptr;
FilteredAudioOutputI2S *out = nullptr;

// Test Tone components
AudioGeneratorWAV *wavGen = nullptr;
EndlessSineSource *sineSource = nullptr;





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
    setXiaoLedMode(LED_MODE_ON);
    
    Serial.println("[Playback] Starting continuous sine wave generator...");
    playStartTime = millis();
    out->SetVolumeGain(1.0f); // Force unity gain
    wavGen->begin(sineSource, (AudioOutput*)out);
    delay(50);
    printI2SRegisters();
}

// SX1262 LoRa module connections (only initialized in standard offline mode)
#if (TIME_SYNC_MODE == 0)
SX1262 radio = new Module(41, 39, 42, 40);
#endif

// WiFi WebServer instance
WebServer server(80);

// Forward declarations
void goToSleep();


// Deep sleep transition helper
void goToSleep() {
#if (DEBUG_NO_SLEEP == 1)
  Serial.println("[Power] DEBUG_NO_SLEEP is active. Skipping deep sleep...");
  return;
#endif

  Serial.println("[Power] Transitioning to Deep Sleep...");
  
  muteAmplifier();
  setXiaoLedMode(LED_MODE_OFF);
  setWioLedMode(LED_MODE_OFF);
  
  gpio_hold_en(GPIO_NUM_3); // D2 / GPIO 3
  gpio_deep_sleep_hold_en();
  
#if (TIME_SYNC_MODE == 0)
  radio.sleep();
#endif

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
  bool rawState = getWioButtonRawState();
  
  if (rawState != lastRawState) {
    lastDebounceTime = millis();
  }
  lastRawState = rawState;
  
  if ((millis() - lastDebounceTime) >= BUTTON_DEBOUNCE_MS) {
    if (rawState != debouncedState) {
      debouncedState = rawState;
      
      if (debouncedState == LOW) {
        buttonPressTime = millis();
        buttonHeldChecked = false;
      } else {
        uint32_t holdDuration = millis() - buttonPressTime;
        if (holdDuration < BUTTON_LONG_PRESS_MS) {
          buttonClickCount++;
          lastClickTime = millis();
          clickTimerActive = true;
        }
      }
    }
  }
  
  if (debouncedState == LOW && !buttonHeldChecked) {
    if ((millis() - buttonPressTime) >= BUTTON_LONG_PRESS_MS) {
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
  
  if (clickTimerActive && (millis() - lastClickTime >= BUTTON_CLICK_TIMEOUT)) {
    if (buttonClickCount == 1) {
#if (TIME_SYNC_MODE == 1)
      if (TIME_SYNC_MASTER) {
        TimeSyncLoRa::broadcastPlayTrigger(SYNC_PLAY_FILE, 1000); // Trigger in 1000 ms
      } else {
        // Slave single-press cycles DSP mode
        currentDspMode = (currentDspMode % 5) + 1;
        Serial.printf("[Button] Slave cycled DSP Mode to: %d\n", currentDspMode);
      }
#elif (TIME_SYNC_MODE == 2)
      if (TIME_SYNC_MASTER) {
        TimeSyncEspNow::broadcastPlayTrigger(SYNC_PLAY_FILE, 1000); // Trigger in 1000 ms
      } else {
        // Slave single-press cycles DSP mode
        currentDspMode = (currentDspMode % 5) + 1;
        Serial.printf("[Button] Slave cycled DSP Mode to: %d\n", currentDspMode);
      }
#else
      Serial.println("[Button] Single-press detected! Playing test tone...");
      playTestTone();
#endif
    } else if (buttonClickCount == 2) {
#if (TIME_SYNC_MODE == 1 || TIME_SYNC_MODE == 2)
      // Double click cycles volume gain
      float curVol = getTargetVolume_log();
      if (curVol < 0.05f) setTargetVolume_log(0.05f);
      else if (curVol < 0.10f) setTargetVolume_log(0.10f);
      else if (curVol < 0.20f) setTargetVolume_log(0.20f);
      else if (curVol < 0.50f) setTargetVolume_log(0.50f);
      else setTargetVolume_log(VOLUME_LOG_MIN);
      
      if (out) {
        out->SetVolumeGain(getTargetVolume_log());
      }
      Serial.printf("[Button] Cycled Volume Gain to: %.3f\n", getTargetVolume_log());
#endif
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
  Serial.print("  GPIO 21 (Wio Button):          "); Serial.println(digitalRead(BUTTON_PIN));
  Serial.print("  D4 (GPIO 5 / I2S_BCLK):        "); Serial.println(digitalRead(D4));
  Serial.print("  GPIO 48 (Status LED):          "); Serial.println(digitalRead(LED_PIN));
  Serial.print("  D6 (GPIO 43 / I2S_DOUT):       "); Serial.println(digitalRead(D6));
  Serial.print("  D7 (GPIO 44 / I2S_LRCK):       "); Serial.println(digitalRead(D7));
  Serial.print("  D8 (GPIO 7 / LORA_SCK):        "); Serial.println(digitalRead(D8));
  Serial.print("  D9 (GPIO 8 / LORA_MISO):       "); Serial.println(digitalRead(D9));
  Serial.print("  D10 (GPIO 9 / LORA_MOSI):      "); Serial.println(digitalRead(D10));
  Serial.println("--------------------------------\n");
  Serial.flush();
  
#if (NODE_ID != 0)
  bool buttonState = (getWioButtonRawState() == LOW);
  
  if (wakeup_cause == ESP_SLEEP_WAKEUP_EXT0 || wakeup_cause == ESP_SLEEP_WAKEUP_EXT1 || buttonState) {
    Serial.println("[Button] Boot/Wakeup triggered by Button.");
    setXiaoLedMode(LED_MODE_ON); // Turn green LED ON
    playRandomSound();
  } else {
    Serial.println("[System] Timer wakeup. Triggering playback...");
    setXiaoLedMode(LED_MODE_ON); // Turn green LED ON
    playRandomSound();
  }
#else
  Serial.println("[System] NODE 0 running in master broadcast mode. Audio playback skipped.");
#endif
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

  gpio_hold_dis(GPIO_NUM_8); // D9 / GPIO 8 (MISO / Mute / Vbat)
  gpio_hold_dis(GPIO_NUM_3); // D2 / GPIO 3 (LoRa RST)
  rtc_gpio_deinit(GPIO_NUM_4); // D3 / GPIO 4

  initLedsAndButtons();
  updateLedsAndButtons(); // Perform initial sample

#if (TIME_SYNC_MODE == 1)
  if (!TimeSyncLoRa::init(TIME_SYNC_MASTER)) {
    Serial.println("[System] LoRa TimeSync Init Failed!");
  }
#elif (TIME_SYNC_MODE == 2)
  if (!TimeSyncEspNow::init(TIME_SYNC_MASTER)) {
    Serial.println("[System] ESP-NOW TimeSync Init Failed!");
  }
#else
  Serial.println("[LoRa] SX1262 LoRa module disabled. D8/D9/D10 pins freed.");
#endif

  buttonLastState = getWioButtonRawState();
  lastRawState = buttonLastState;
  debouncedState = buttonLastState;
  if (buttonLastState == LOW) {
    buttonPressTime = millis();
  }

#if (NODE_ID != 0)
  unmuteAmplifier();
#endif

  // Mount LittleFS filesystem
  initFileSystem();
  
  // Scan sounds in storage
  scanSoundFiles();

#if (NODE_ID != 0)
  // Setup I2S Audio Pipeline
  audioLogger = &Serial;
  out = new FilteredAudioOutputI2S();
  out->SetVolumeGain(getTargetVolume_log());
  out->SetPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  mp3 = new AudioGeneratorMP3();
#endif

  checkOtaAndResetTriggers();
  
#if (NODE_ID == 0)
  // Setup Virtual Power Rails for NODE 0 potentiometers
  // NODE0 acting as Master and controller, not playing sound itself (freeing DAC-pins during development)
  pinMode(VIRTUAL_3V3_PIN1, OUTPUT);
  digitalWrite(VIRTUAL_3V3_PIN1, HIGH);
  pinMode(VIRTUAL_3V3_PIN2, OUTPUT);
  digitalWrite(VIRTUAL_3V3_PIN2, HIGH);
#endif
  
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

#if (TIME_SYNC_MODE == 1 || TIME_SYNC_MODE == 2)
static uint32_t scheduledPlayTime = 0;
static bool playScheduled = false;
static char scheduledPlayFile[64] = {0};

void enterLightSleepIfNeeded() {
#if (DEBUG_NO_SLEEP == 1 || NODE_ID == 0)
  return;
#endif

  // Only enter light sleep if not in OTA mode, no active audio, and no play scheduled
  bool isAudioActive = (mp3 && mp3->isRunning()) || (wavGen && wavGen->isRunning());
  if (!otaModeActive && !isAudioActive && !playScheduled) {
    Serial.flush();
    
    // Lock D9 (GPIO 8) LOW to mute amplifier during sleep
    pinMode(AMP_SD_PIN, OUTPUT);
    digitalWrite(AMP_SD_PIN, LOW);
    gpio_hold_en(GPIO_NUM_8);
    
    // Enable wakeup on LoRa DIO1 (D0 / GPIO 1) going HIGH
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_1, 1);
    
    // Enable wakeup on Wio Button (GPIO 21) going LOW
    esp_sleep_enable_ext1_wakeup(1ULL << 21, ESP_EXT1_WAKEUP_ANY_LOW);
    
    esp_light_sleep_start();
    
    // Release D9 hold immediately upon waking up
    gpio_hold_dis(GPIO_NUM_8);
  }
}
#endif

void handleSerialCommands() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.length() == 0) return;

    if (cmd.startsWith("v")) {
      int pct = cmd.substring(1).toInt();
      pct = constrain(pct, 0, 100);
      
      setTargetVolume_pct(pct);
      
      if (out) {
        out->SetVolumeGain(getTargetVolume_log());
      }
      Serial.printf("[Serial] Volume updated to: %d%% (Gain: %.3f)\n", pct, getTargetVolume_log());
    } 
    else if (cmd.startsWith("m")) {
      int mode = cmd.substring(1).toInt();
      if (mode >= 1 && mode <= 5) {
        currentDspMode = mode;
        Serial.printf("[Serial] DSP Mode updated to: %d\n", currentDspMode);
      } else {
        Serial.println("[Serial] Error: DSP Mode must be 1 to 5");
      }
    }
  }
}

void loop() {
  updateLedsAndButtons();
  handleSerialCommands();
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
      setXiaoLedMode(LED_MODE_OFF);
    } else if (!wavGen->loop()) {
      Serial.println("[Playback] Test tone finished.");
      wavGen->stop();
      muteAmplifier();
      setXiaoLedMode(LED_MODE_OFF);
    }
    delay(1); // Yield to prevent USB CDC serial task starvation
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
      setXiaoLedMode(LED_MODE_OFF);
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
    delay(1); // Yield to prevent USB CDC serial task starvation
  }

#if (TIME_SYNC_MODE == 1)
  TimeSyncLoRa::update();
#if (NODE_ID == 0)
  // NODE 0: Broadcast potentiometer and button data 5 times per second (200 ms)
  static unsigned long lastNode0Broadcast = 0;
  if (millis() - lastNode0Broadcast >= 200) {
    lastNode0Broadcast = millis();
    TimeSyncLoRa::sendNode0Data((uint8_t)debouncedState);
  }
#endif
  if (TimeSyncLoRa::isSynced()) {
    setWioLedMode(LED_MODE_BLINK_FAST);
  } else {
    setWioLedMode(LED_MODE_BLINK_SLOW);
  }
#elif (TIME_SYNC_MODE == 2)
  TimeSyncEspNow::update();
  if (TimeSyncEspNow::isSynced()) {
    setWioLedMode(LED_MODE_BLINK_FAST);
  } else {
    setWioLedMode(LED_MODE_BLINK_SLOW);
  }
#else
  setWioLedMode(LED_MODE_OFF);
#endif

#if (TIME_SYNC_MODE == 1 || TIME_SYNC_MODE == 2)
  {
    char triggerFile[32] = {0};
    uint32_t triggerTime = 0;
    bool hasTrigger = false;
    
    #if (TIME_SYNC_MODE == 1)
      hasTrigger = TimeSyncLoRa::checkPlayTrigger(triggerFile, triggerTime);
    #elif (TIME_SYNC_MODE == 2)
      hasTrigger = TimeSyncEspNow::checkPlayTrigger(triggerFile, triggerTime);
    #endif

    if (hasTrigger) {
      strncpy(scheduledPlayFile, triggerFile, sizeof(scheduledPlayFile) - 1);
      scheduledPlayTime = triggerTime;
      playScheduled = true;
      Serial.printf("[Sync] Scheduled playback of %s at local time: %u (now: %u, delta: %d ms)\n", 
                    scheduledPlayFile, scheduledPlayTime, millis(), (int32_t)(scheduledPlayTime - millis()));
    }

    if (playScheduled && (millis() >= scheduledPlayTime)) {
      playScheduled = false;
      
      if (mp3 && mp3->isRunning()) {
        mp3->stop();
      }
      if (wavGen && wavGen->isRunning()) {
        wavGen->stop();
      }
      
      unmuteAmplifier();
      delay(15);
      setXiaoLedMode(LED_MODE_ON); // Turn green LED ON
      
      Serial.printf("[Sync] Triggering play of: %s\n", scheduledPlayFile);
      playSound(scheduledPlayFile);
      playStartTime = millis();
    }
  }
#endif

  static unsigned long lastDebugPrint = 0;
  if (millis() - lastDebugPrint > 500) {
    lastDebugPrint = millis();
    float curTemp = readCPUTemperature();
    bool loraOk = false;
#if (TIME_SYNC_MODE == 1)
    loraOk = TimeSyncLoRa::checkHardwareConnection();
#endif
    if (NODE_ID != 0) {
      Serial.printf("[System] Mode: %d | AMP: %s | Gain: %.3f | Bat: %.1f V | CPU: %.0f C | LORA: %s\n",
                    currentDspMode, 
                    ampIsUnmuted ? "ON" : "OFF", 
                    getTargetVolume_log(), 
                    readVbat(), 
                    curTemp,
#if (TIME_SYNC_MODE == 1)
                    loraOk ? "OK" : "NOK"
#else
                    "N/A"
#endif
      );
    } else {
      // MASTER NODE0
      #if 0
        // Disable main loop print, since LORA send will print the same info
        Serial.printf("[System] MASTER: POT1: %.3f | POT2: %.3f | Button: %d | CPU: %.0f C\n",
                      readPot2_scaled(), // Pot 1 (Volume, wiper on D5)
                      readPot1_scaled(), // Pot 2 (DSP, wiper on D9)
                      debouncedState,
                      curTemp
        );
      #endif
    }
  }

#if (TIME_SYNC_MODE == 1 || TIME_SYNC_MODE == 2)
  enterLightSleepIfNeeded();
#endif
}
