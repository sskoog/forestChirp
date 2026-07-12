// ForestChirp main code
// Borderland art project 2026
// Stefan Skoog
#include <Arduino.h>
#include <AudioGeneratorWAV.h>
#include <AudioGeneratorMP3.h>
#include <AudioFileSource.h>
#include <RadioLib.h>
#include "config.h"
#include "forest_protocol.h"
#include <driver/rtc_io.h>
#include <driver/temp_sensor.h>
#include <driver/i2s.h>
#include <WebServer.h>
#include <driver/gpio.h> // For gpio_hold_en/dis
#include "audio_output.h"
#include "fs_manager.h"
#include "ota.h"
#include "adc.h"
#include "leds_buttons.h"

#include "time_sync_lora.h"

class EndlessSineSource;

// Potentiometer connection flags (auto-detected at boot)
bool pot1Connected = false;
bool pot2Connected = false;

// DSP Mode state
volatile int currentDspMode = 3; // Default to Mode 3 (1st-order HP filter) in sync mode
volatile bool ampIsMuted = true;

// Class for dummy output (when no audio sink is connected)
class NullPrint : public Print {
public:
    size_t write(uint8_t c) override { return 1; }
    size_t write(const uint8_t *buffer, size_t size) override { return size; }
};
static NullPrint nullPrint;

// Keep track of aboslute path to currently played mp3 file
extern String currentPlayingFile;



// Audio decoder & output pointers
AudioGeneratorMP3 *mp3 = nullptr;
FilteredAudioOutputI2S *out = nullptr;

// Test Tone components
AudioGeneratorWAV *wavGen = nullptr;
EndlessSineSource *sineSource = nullptr;
uint32_t playStartTime = 0;

// Sine wave generator parameters (can be controlled via pots)
volatile float toneFrequency = 444.0f;  // # A1
volatile float targetVolume = VOLUME_DEFAULT;
// ??
volatile int audioPostGraceTimeMs = 40;
volatile int targetPlaybackDelayMs = 0;

// Parameters for Hilbert transform mixing (spatial audio effects)
extern volatile int16_t activeDqsDegrees;
extern volatile int16_t activeDfsFreqMh;
// Node spatial configurations array for LoRa broadcasts
TimeSyncLoRa::NodeConfig targetNodeConfigs[5] = {
  {0, 0},         // Node A (Master)
  {0, 0},         // Dummy
  {0, 0},         // Dummy
  {0, 0},         // Dummy
  {0, 0}          // Dummy
  //  {0, 0},         // Node A (Master)
  //  {90, 500},      // Node B: 90 deg, +0.5 Hz (500 mH)
  //  {180, -500},    // Node C: 180 deg, -0.5 Hz (-500 mH)
  //  {270, 1000},    // Node D: 270 deg, +1.0 Hz (1000 mH)
  //  {0, -1000}      // Node E: 0 deg, -1.0 Hz (-1000 mH)
};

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
    ampIsMuted = true;
}

void unmuteAmplifier() {
    pinMode(AMP_SD_PIN, INPUT);
    ampIsMuted = false;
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
    setWioLedMode(LED_MODE_ON);
    
    Serial.println("[Playback] Starting continuous sine wave generator...");
    playStartTime = millis();
    out->SetVolumeGain(1.0f); // Force unity gain
    wavGen->begin(sineSource, (AudioOutput*)out);
    delay(50);
}



// WiFi WebServer instance
WebServer server(80);

// Forward declarations
void goToSleep();

void printPinStatus() {
  Serial.println("Pin States right before sleep (1=HIGH, 0=LOW):");
  Serial.print("  D0 (GPIO 1 ):   "); Serial.println(digitalRead(D0));
  Serial.print("  D1 (GPIO 2 ):   "); Serial.println(digitalRead(D1));
  Serial.print("  D2 (GPIO 3 ):   "); Serial.println(digitalRead(D2));
  Serial.print("  D3 (GPIO 4 ):   "); Serial.println(digitalRead(D3));
  Serial.print("  D4 (GPIO 5 ):   "); Serial.println(digitalRead(D4));
  Serial.print("  D5 (GPIO 6 ):   "); Serial.println(digitalRead(D5));
  Serial.print("  D6 (GPIO 43 ):  "); Serial.println(digitalRead(D6));
  Serial.print("  D7 (GPIO 44 ):  "); Serial.println(digitalRead(D7));
  Serial.print("  D8 (GPIO 7 ):   "); Serial.println(digitalRead(D8));
  Serial.print("  D9 (GPIO 8 ):   "); Serial.println(digitalRead(D9));
  Serial.print("  D10 (GPIO 9 ):  "); Serial.println(digitalRead(D10));
}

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
  
  TimeSyncLoRa::sleep();

  esp_sleep_enable_timer_wakeup(PLAY_INTERVAL * 1000ULL);
  
  rtc_gpio_init(GPIO_NUM_4);
  rtc_gpio_set_direction(GPIO_NUM_4, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en(GPIO_NUM_4);
  rtc_gpio_pulldown_dis(GPIO_NUM_4);
  
  esp_sleep_enable_ext1_wakeup(1ULL << GPIO_NUM_4, ESP_EXT1_WAKEUP_ANY_LOW);

  printPinStatus();

  Serial.println("[Power] Deep Sleep active. Goodnight. Waiting 5s before shutting down USB...");
  Serial.flush();
  delay(5000);
  
  esp_deep_sleep_start();
}

void onButtonSingleClick() {
  if (TimeSyncLoRa::radioMode > 0) {
    if (NODE_ID == NODE_A) {
      if (!mp3Files.empty()) {
        int idx = random(0, mp3Files.size());
        String target = "/" + mp3Files[idx];
        TimeSyncLoRa::broadcastPlayTrigger(target.c_str(), targetPlaybackDelayMs, targetNodeConfigs);
      } else {
        Serial.println("[Button] Master single-press: No MP3 files in LittleFS to broadcast!");
      }
    } else {
      Serial.println("[Button] Slave single-press: Playing random bird sound...");
      if (mp3 && mp3->isRunning()) {
        mp3->stop();
      }
      if (wavGen && wavGen->isRunning()) {
        wavGen->stop();
      }
      playRandomSound();
      playStartTime = millis();
    }
  } else {
    Serial.println("[Button] Single-press detected! Playing random bird sound...");
    if (mp3 && mp3->isRunning()) {
      mp3->stop();
    }
    if (wavGen && wavGen->isRunning()) {
      wavGen->stop();
    }
    playRandomSound();
    playStartTime = millis();
  }
}

void onButtonDoubleClick() {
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
}

void onButtonLongPress() {
  Serial.println("[Button] Long press detected! Entering OTA Mode.");
  for (int i = 0; i < 8; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(80);
    digitalWrite(LED_PIN, LOW);
    delay(80);
  }
  enterOTAMode();
}

void onButtonFiveClicks() {
  Serial.println("[Button] Rapid 5-click toggle detected! Resetting ESP32...");
  for (int i = 0; i < 6; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(50);
    digitalWrite(LED_PIN, LOW);
    delay(50);
  }
  ESP.restart();
}

class ButtonDebouncer {
public:
    bool debouncedState = HIGH;
    bool lastRawState = HIGH;
    uint32_t lastDebounceTime = 0;
    
    uint32_t pressTime = 0;
    bool heldChecked = false;
    uint32_t lastClickTime = 0;
    int clickCount = 0;
    bool clickTimerActive = false;
    const char* name;

    ButtonDebouncer(const char* btnName) : name(btnName) {}

    void update(bool rawState, uint32_t debounceMs, uint32_t longPressMs) {
        if (rawState != lastRawState) {
            lastDebounceTime = millis();
        }
        lastRawState = rawState;
        
        if ((millis() - lastDebounceTime) >= debounceMs) {
            if (rawState != debouncedState) {
                debouncedState = rawState;
                
                if (debouncedState == LOW) {
                    pressTime = millis();
                    heldChecked = false;
                } else {
                    uint32_t holdDuration = millis() - pressTime;
                    if (holdDuration < longPressMs) {
                        clickCount++;
                        lastClickTime = millis();
                        clickTimerActive = true;
                    }
                }
            }
        }
        
        if (debouncedState == LOW && !heldChecked) {
            if ((millis() - pressTime) >= longPressMs) {
                heldChecked = true;
                Serial.printf("[%s] Long press triggered.\n", name);
                onButtonLongPress();
            }
        }
        
        if (clickTimerActive && (millis() - lastClickTime >= BUTTON_CLICK_TIMEOUT)) {
            if (clickCount == 1) {
                Serial.printf("[%s] Single click triggered.\n", name);
                onButtonSingleClick();
            } else if (clickCount == 2) {
                Serial.printf("[%s] Double click triggered.\n", name);
                onButtonDoubleClick();
            } else if (clickCount >= 5) {
                Serial.printf("[%s] Five clicks triggered.\n", name);
                onButtonFiveClicks();
            }
            clickCount = 0;
            clickTimerActive = false;
        }
    }
};

ButtonDebouncer wioButton("WioButton");
ButtonDebouncer extButton("ExtButton");

uint8_t nodeID_check(uint8_t node_ID) {
  // Sanity check node_ID and clamp to valid range
  if (node_ID > 5) {
    node_ID = NODE_A;
  } else if (node_ID < 0) {
    node_ID = NODE_A;
  }
  return node_ID;
}

void pot1_to_dqs(uint8_t node_ID) {
  // Apply pot1 to DQS to node_ID 
  // Audio phase delay through Hilbert transform
  // Output range 0 - 360 deg 
  float p1 = getPot1_scaled();
  int16_t dqs = (int16_t)roundf(p1 * 360.0f);
  dqs = constrain(dqs, 0, 360);
  node_ID = nodeID_check(node_ID);
  targetNodeConfigs[node_ID].dqs_degrees = dqs;
  activeDqsDegrees = dqs;
}

void pot2_to_dfs(uint8_t node_ID) {
  // Aplly pot2 to DFS to node_ID
  // Audio continuous frequency shit via Hilbert transform
  // Output range 0 - 2000 mHz
  const int16_t max_dfs = 2000; // 2.0 Hz 
  float p2 = getPot2_scaled();
  int16_t dfs = (int16_t)roundf(p2 * max_dfs);
  dfs = constrain(dfs, 0, max_dfs);
  node_ID = nodeID_check(node_ID);
  targetNodeConfigs[node_ID].dfs_freq_mHz = dfs;
  activeDfsFreqMh = dfs;
}


void applyADCvalues() {
  // Use ADC values and apply them to whatever function needed.
  // Assuming all ADC-readings are already done by periodic task
  
  // 2. Call getPot1_frequency() and getPot1_volume() to update variables
  if (TimeSyncLoRa::radioMode == 0 || NODE_ID == NODE_A) {
    // Master Node and radio OFF: Local testing only?
    // TBD
  }
  
  // Use pot1 to set volume (if connected)
  if (0) {  // DISABLED
    if (pot1Connected) {
      setTargetVolume_log( getPot1_log() );
    }
  }

  if (NODE_ID == NODE_A) {
    // Use pot1 to set DQS on master node
    pot1_to_dqs(NODE_ID);  
  }

  if (NODE_ID == NODE_A) {
    // Use pot2 to set DFS on master node
    pot2_to_dfs(NODE_ID);
  }
}


void hardwareTimerTask(void *pvParameters) {
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(20); // 20 ms = 50 Hz
  
  for (;;) {
    vTaskDelayUntil(&xLastWakeTime, xFrequency);
    
    // 1. Update LEDs and read raw button states
    updateLedsAndButtons();
    
    // 2. Debounce and process buttons
    wioButton.update(getWioButtonRawState(), BUTTON_DEBOUNCE_MS, BUTTON_LONG_PRESS_MS);
    extButton.update(getExternalButtonRawState(), BUTTON_DEBOUNCE_MS, BUTTON_LONG_PRESS_MS);
    
    // 3. Update ADC readings
    updateAdcReadings();


  }
}

void checkOtaAndResetTriggers() {
  esp_sleep_wakeup_cause_t wakeup_cause = esp_sleep_get_wakeup_cause();
  esp_reset_reason_t reset_reason = esp_reset_reason();
  delay(500); // Give USB CDC serial monitor extra time to connect and display boot logs
  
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
  
  Serial.print("Reset Reason: ");
  switch (reset_reason) {
    case ESP_RST_POWERON:   Serial.println("POWERON (Normal Power-on)"); break;
    case ESP_RST_EXT:       Serial.println("EXT (External Pin Reset / Reset Button)"); break;
    case ESP_RST_SW:        Serial.println("SW (Software Reset / esp_restart)"); break;
    case ESP_RST_PANIC:     Serial.println("PANIC (Software Crash)"); break;
    case ESP_RST_INT_WDT:   Serial.println("INT_WDT (Interrupt Watchdog)"); break;
    case ESP_RST_TASK_WDT:  Serial.println("TASK_WDT (Task Watchdog)"); break;
    case ESP_RST_WDT:       Serial.println("WDT (Other Watchdog)"); break;
    case ESP_RST_DEEPSLEEP: Serial.println("DEEPSLEEP"); break;
    case ESP_RST_BROWNOUT:  Serial.println("BROWNOUT (Voltage Sag / Brownout Detector)"); break;
    case ESP_RST_SDIO:      Serial.println("SDIO"); break;
    default:                Serial.println(reset_reason); break;
  }
  
  printPinStatus();

  Serial.flush();
  
  bool buttonState = (getWioButtonRawState() == LOW);
  
  if (wakeup_cause == ESP_SLEEP_WAKEUP_EXT0 || wakeup_cause == ESP_SLEEP_WAKEUP_EXT1 || buttonState) {
    Serial.println("[Button] Boot/Wakeup triggered by Button.");
    setWioLedMode(LED_MODE_ON); // Turn green LED ON
    playSound("/initialized.mp3");
  } else {
    Serial.println("[System] Timer wakeup. Triggering playback...");
    setWioLedMode(LED_MODE_ON); // Turn green LED ON
    playSound("/initialized.mp3");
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

void setup() {
  Serial.begin(115200);
  delay(10);
  
  detect_potentiometers();
  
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

  gpio_hold_dis((gpio_num_t)AMP_SD_PIN); // D2 / GPIO 3 (Mute / Vsense)
  gpio_hold_dis(GPIO_NUM_8);             // D9 / GPIO 8 (LoRa MISO)
  rtc_gpio_deinit(GPIO_NUM_4);           // D3 / GPIO 4

  // Amplifier should be muted as default
  muteAmplifier();

  initLedsAndButtons();
  updateLedsAndButtons(); // Perform initial sample

  if (!TimeSyncLoRa::init(NODE_ID == NODE_A)) {
    Serial.println("[System] LoRa TimeSync Init Failed!");
  }

  wioButton.debouncedState = getWioButtonRawState();
  wioButton.lastRawState = getWioButtonRawState();
  extButton.debouncedState = getExternalButtonRawState();
  extButton.lastRawState = getExternalButtonRawState();

  // Mount LittleFS filesystem
  initFileSystem();
  
  // Scan sounds in storage
  scanSoundFiles();

  // Setup I2S Audio Pipeline
  audioLogger = &nullPrint;
  out = new FilteredAudioOutputI2S();
  out->SetVolumeGain(getTargetVolume_log());
  out->SetPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  mp3 = new AudioGeneratorMP3();

  checkOtaAndResetTriggers();
  
  // Populate initial readings to fill the ring buffers immediately
  for (int i = 0; i < 21; i++) {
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
  
  // Start the unified 50 Hz background hardware processing task on Core 1
  xTaskCreatePinnedToCore(hardwareTimerTask, "hwTask", 4096, NULL, 1, NULL, 1);
}

unsigned long lastPlaybackTime = 0;

static uint32_t scheduledPlayTime = 0;
static bool playScheduled = false;
static char scheduledPlayFile[64] = {0};

void enterLightSleepIfNeeded() {
  return;
#if (DEBUG_NO_SLEEP == 1 || NODE_ID == NODE_A)
  return;
#endif

  // Only enter light sleep if not in OTA mode, no active audio, and no play scheduled
  bool isAudioActive = (mp3 && mp3->isRunning()) || (wavGen && wavGen->isRunning());
  if (!otaModeActive && !isAudioActive && !playScheduled) {
    Serial.flush();
    
    // Lock AMP_SD_PIN LOW to mute amplifier during sleep
    pinMode(AMP_SD_PIN, OUTPUT);
    digitalWrite(AMP_SD_PIN, LOW);
    gpio_hold_en((gpio_num_t)AMP_SD_PIN);
    
    // Enable wakeup on LoRa DIO1 (GPIO 39) going HIGH
    gpio_wakeup_enable((gpio_num_t)LORA_DIO1, GPIO_INTR_HIGH_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    
    // Enable wakeup on Wio Button (GPIO 21) going LOW
    esp_sleep_enable_ext1_wakeup(1ULL << 21, ESP_EXT1_WAKEUP_ANY_LOW);
    
    esp_light_sleep_start();
    
    // Release AMP_SD_PIN hold immediately upon waking up
    gpio_hold_dis((gpio_num_t)AMP_SD_PIN);
  }
}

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
    else if (cmd.startsWith("d")) {
      int ms = cmd.substring(1).toInt();
      if (ms >= 0 && ms <= 1000) {
        targetPlaybackDelayMs = ms;
        Serial.printf("[Serial] Broadcast Playback Delay updated to: %d ms\n", targetPlaybackDelayMs);
      } else {
        Serial.println("[Serial] Error: Delay must be between 0 and 1000 ms");
      }
    } 
    else if (cmd.startsWith("p")) {
      Serial.println("\n[Serial] Simulating Master single-press button click...\n");
      onButtonSingleClick();
    }
    else if (cmd.startsWith("m")) {
      int mode = cmd.substring(1).toInt();
      if (mode >= 1 && mode <= 5) {
        currentDspMode = mode;
        Serial.printf("\n[Serial] DSP Mode updated to: %d\n\n", currentDspMode);
      } else {
        Serial.println("[Serial] Error: DSP Mode must be 1 to 5");
      }
    }
    else if (cmd.startsWith("c")) {
      int node_idx = 0;
      int dqs = 0;
      int dfs = 0;
      if (sscanf(cmd.c_str(), "c %d %d %d", &node_idx, &dqs, &dfs) == 3) {
        if (node_idx >= 0 && node_idx < 5) {
          targetNodeConfigs[node_idx].dqs_degrees = (int16_t)dqs;
          targetNodeConfigs[node_idx].dfs_freq_mHz = (int16_t)dfs;
          Serial.printf("\n[Serial] Node %d configuration updated: DQS=%d deg, DFS=%d mHz\n\n", 
                        node_idx, dqs, dfs);
          // If we updated the local node configuration, apply it immediately
          if (node_idx == NODE_ID) {
            activeDqsDegrees = (int16_t)dqs;
            activeDfsFreqMh = (int16_t)dfs;
            Serial.printf("[Serial] Master local spatial config applied: DQS=%d deg, DFS=%d mHz\n\n", 
                          activeDqsDegrees, activeDfsFreqMh);
          }
        } else {
          Serial.println("\n[Serial] Error: Node ID must be 0 to 4 (A to E)\n");
        }
      } else {
        Serial.println("\n[Serial] Error: Invalid format. Use 'c <node_id> <dqs_degrees> <dfs_freq_mHz>'\n");
      }
    }
  }
}


void printStatusSerial() {
  static unsigned long lastDebugPrintSecond = 0;
  
  // Get synchronized time via LoRa (or local fallback)
  unsigned long currentMasterSecond = TimeSyncLoRa::getMasterTime() / 1000;
  
  if (currentMasterSecond != lastDebugPrintSecond) {
    // Only make printout if time is mature enough for it (e.g. once per second)
    lastDebugPrintSecond = currentMasterSecond;
    
    float cpuTemperature = readCPUTemperature();
    float batVoltage = getVbat();
    bool loraStatus = (TimeSyncLoRa::radioMode != 0) && TimeSyncLoRa::checkHardwareConnection();

    uint32_t tsyncMs = TimeSyncLoRa::getTimeSinceLastSyncMs();
    char syncStr[16];
    if (tsyncMs == 999999) {
        strcpy(syncStr, "never");
    } else {
        sprintf(syncStr, "%05u", tsyncMs / 10);
    }

    // 1. Header with Node letter
    Serial.printf("[Node %c] | ", 
                  'A' + NODE_ID
                  );
    
    // 2. Up-time, Master-time, and Sync-time (using %5s for the sync time to handle both "never" and 5-digit padded number)
    Serial.printf("Time: %07u %07u %5s | ",
                  millis() / 10,
                  TimeSyncLoRa::getMasterTime() / 10,
                  syncStr
                  );

    // 3. LoRa radio status
    Serial.printf("LoRa: %s | ", 
                  TimeSyncLoRa::radioMode == 0 ? "OFF" : "ON"
                  );

    // 4. Audio status (DSP Mode, Volume, Mute state)
    Serial.printf("Audio: %d %0.2f %s | ",
                  currentDspMode,
                  getTargetVolume_log(),
                  !ampIsMuted ? " ON" : "OFF"
                  );

    // 5. Battery voltage and CPU temperature
    Serial.printf("Bat: %.1f V | CPU: %.0f C | ",
                  batVoltage,
                  cpuTemperature
                  );

    // 6. Button status
    Serial.printf("Btns: %d %d | ", 
                  wioButton.debouncedState,
                  extButton.debouncedState
                  );


    // 7. Potentiometer (printed as uint8_t, after digital filtering)
    char p1Str[8];
    char p2Str[8];
    if (pot1Connected) {
        sprintf(p1Str, "%3u", getPot1_uint8());
    } else {
        strcpy(p1Str, "N/A");
    }
    if (pot2Connected) {
        sprintf(p2Str, "%3u", getPot2_uint8());
    } else {
        strcpy(p2Str, "N/A");
    }
    Serial.printf("Pots: %3s %3s | ",
                  p1Str,
                  p2Str
                  );
    
    // End long string with newline
    Serial.printf("\n");
  }
}

void loop() {
  // MAIN LOOP
  handleSerialCommands();
  if (otaModeActive) {
    handleOTAServer();
    checkOtaTimeout();
    return;
  }

  if (out) {
    // An audio stream is ongoing, set the target volume and apply it to the audio output
      out->SetVolumeGain( getTargetVolume_log() );
  }
  if (wavGen && wavGen->isRunning()) {
    if (millis() - playStartTime > 5000) {
      Serial.println("[Playback] Test tone finished (5 second limit reached).");
      wavGen->stop();
      muteAmplifier();
      setWioLedMode(LED_MODE_OFF);
    } else if (!wavGen->loop()) {
      Serial.println("[Playback] Test tone finished.");
      wavGen->stop();
      muteAmplifier();
      setWioLedMode(LED_MODE_OFF);
    }
    yield(); // Yield to prevent USB CDC serial task starvation
  }

  // Poll non-blocking audio playback state machine transitions
  handleAudioState();

  if (TimeSyncLoRa::radioMode != 0) {
    TimeSyncLoRa::update();
  }

  if (TimeSyncLoRa::radioMode != 0) {
    char triggerFile[32] = {0};
    uint32_t triggerTime = 0;
    bool hasTrigger = false;
    
    hasTrigger = TimeSyncLoRa::checkPlayTrigger(triggerFile, triggerTime);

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
      // DO NOT UNMUTE AMPLIFIER HERE! 
      // It's dealt with intelligently in playSound()!
      setWioLedMode(LED_MODE_ON); // Turn green LED ON
      
      Serial.printf("[Sync] Triggering play of: %s\n", scheduledPlayFile);
      playSound(scheduledPlayFile);
      playStartTime = millis();
    }
  }

  printStatusSerial();

  // Update XIAO_LED based on audio playback state
  bool isAudioActive = (mp3 && mp3->isRunning()) || (wavGen && wavGen->isRunning());
  if (isAudioActive) {
    setXiaoLedMode(LED_MODE_BLINK_FAST);
  } else {
    setXiaoLedMode(LED_MODE_OFF);
  }

  if (TimeSyncLoRa::radioMode != 0) {
    enterLightSleepIfNeeded();
  }
}
