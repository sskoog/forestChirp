#include <Arduino.h>
#include <LittleFS.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>
#include <AudioGeneratorWAV.h>
#include <AudioFileSource.h>
#include <AudioOutputI2S.h>
#include <RadioLib.h>
#include "forest_protocol.h"
#include <vector>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <driver/rtc_io.h>
#include <driver/temp_sensor.h>
#include <driver/i2s.h>

#define DEBUG_NO_SLEEP 1 // Set to 1 to disable deep sleep and enable active serial debugging

// ESP32-S3 Pin Definitions (Seeed Studio XIAO ESP32-S3 Pinout)
#define I2S_BCLK      D4  // GPIO 5 (Silkscreen D4)
#define I2S_LRCK      D10 // GPIO 9 (Silkscreen D10) - Relocated to avoid UART RX0 conflict
#define I2S_DOUT      D9  // GPIO 8 (Silkscreen D9) - Relocated to avoid UART TX0 conflict
#define POT_VCC_PIN   D6  // GPIO 43 (Silkscreen D6) - Configure as virtual 3.3V source for pots
#define AMP_SD_PIN    D2  // GPIO 3 (Silkscreen D2) - Active-HIGH to enable TPA3118 Amp. Held LOW during deep sleep to prevent noise.

#define BUTTON_PIN      D3  // GPIO 4 (Silkscreen D3) - Active-LOW Button Input (connected to physical GND, shared with LORA_SPI_NSS)
#define LED_PIN         D5  // GPIO 6 (Silkscreen D5) - Active-HIGH Status LED (shared with LORA_RF_SW1)
#define BATTERY_ADC_PIN D0  // GPIO 1 (Silkscreen D0) - Analog input for battery voltage divider

// Configuration Parameters
#define HIGH_PASS_FREQ  200.0f  // Configurable digital high-pass filter cutoff in Hz (set to 200 Hz)
#define PLAY_INTERVAL   15000   // Sleep interval between playbacks (15 seconds in ms)
#define OTA_TIMEOUT     900000  // OTA mode inactive timeout (15 minutes in ms)

// Battery Divider Constants
#define BATTERY_R1      330000.0f   // 330k Ohm high-side resistor
#define BATTERY_R2      100000.0f   // 100k Ohm low-side resistor
#define BATTERY_DIVIDER_RATIO ((BATTERY_R1 + BATTERY_R2) / BATTERY_R2) // 4.30 ratio

// Target tone parameters (controlled via pots)
volatile float targetFrequency = 1000.0f;
volatile float targetVolume = 0.1f;

class EndlessSineSource : public AudioFileSource {
public:
    EndlessSineSource() {
        pos = 0;
        // Set up WAV header
        uint32_t sample_per_sec = 44100;
        uint16_t channels = 1;
        uint16_t bits_per_sample = 16;
        uint32_t bytes_per_sec = sample_per_sec * channels * bits_per_sample / 8;
        uint32_t data_len = 0x7FFF0000; // Large arbitrary length (infinite)
        
        // RIFF chunk
        memcpy(wav_header.riff.chunk_id, "RIFF", 4);
        wav_header.riff.chunk_size = 4 + 8 + 16 + 8 + data_len;
        memcpy(wav_header.riff.format, "WAVE", 4);
        
        // format chunk
        memcpy(wav_header.format.chunk_id, "fmt ", 4);
        wav_header.format.chunk_size = 16;
        wav_header.format.format_tag = 1; // PCM
        wav_header.format.channels = channels;
        wav_header.format.sample_per_sec = sample_per_sec;
        wav_header.format.avg_bytes_per_sec = bytes_per_sec;
        wav_header.format.block_align = channels * bits_per_sample / 8;
        wav_header.format.bits_per_sample = bits_per_sample;
        
        // data chunk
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
                // Header bytes
                d[i] = wav_header.bytes[p];
                i += 1;
            } else {
                // Generate sine samples (16-bit mono = 2 bytes per sample)
                if (i + 1 < len) {
                    int16_t* sampleOut = reinterpret_cast<int16_t*>(d + i);
                    
                    // Accumulate phase based on the current target frequency
                    float phaseStep = (2.0f * PI * targetFrequency) / 44100.0f;
                    phase += phaseStep;
                    if (phase >= 2.0f * PI) {
                        phase -= 2.0f * PI;
                    }
                    
                    // Calculate sine value scaled by targetVolume
                    float raw_val = sinf(phase);
                    float val = raw_val * targetVolume * 32767.0f;
                    
                    // Round and convert to 16-bit
                    *sampleOut = (int16_t)constrain(roundf(val), -32768, 32767);
                    i += 2;
                } else {
                    // Avoid partial sample writes at the end of buffer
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

// DSP Mode state (1: minimal Left channel 1/4, 2: Left channel + volume gain, 3: Stereo mix + volume gain, 4: Left channel + 200Hz HPF + volume gain)
volatile int currentDspMode = 1;

// Custom Audio Output Class for Downmixing and Digital High-Pass Filtering
class FilteredAudioOutputI2S : public AudioOutputI2S {
public:
    FilteredAudioOutputI2S() : AudioOutputI2S(0, EXTERNAL_I2S, 16, APLL_ENABLE) {
        SetLsbJustified(true);
        currentSampleRate = 44100; // Fallback default
        CalculateFilterCoefficients();
        volumeGain = 0.1f; // Default gain
    }
    
    void SetHighPassCutoff(float cutoffHz) {
        // Obsoleted by potentiometer modes
    }

    void SetVolume(uint8_t vol) {
        // Obsoleted by potentiometer SetVolumeGain
    }
    
    void SetVolumeGain(float gain) {
        volumeGain = gain;
    }
    
    virtual bool begin() override {
        // Run standard begin first to set pins and basic state
        bool ret = AudioOutputI2S::begin();
        if (!ret) return false;
        
        // Re-configure for native 32-bit slot width (64 BCLKs per frame) on ESP32-S3
        i2s_driver_uninstall((i2s_port_t)portNo);
        
        i2s_mode_t mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
        i2s_comm_format_t comm_fmt = (i2s_comm_format_t)(lsb_justified ? I2S_COMM_FORMAT_STAND_MSB : I2S_COMM_FORMAT_STAND_I2S);
        
        i2s_config_t i2s_config_dac = {
            .mode = mode,
            .sample_rate = (uint32_t)currentSampleRate,
            .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT, // native 32-bit to force 64 BCLKs per frame
            .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
            .communication_format = comm_fmt,
            .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
            .dma_buf_count = dma_buf_count,
            .dma_buf_len = 128,
            .use_apll = (use_apll == APLL_ENABLE) ? true : false,
            .tx_desc_auto_clear = true,
            .fixed_mclk = 0,
            .mclk_multiple = I2S_MCLK_MULTIPLE_256,
            .bits_per_chan = I2S_BITS_PER_CHAN_32BIT
        };
        
        if (i2s_driver_install((i2s_port_t)portNo, &i2s_config_dac, 0, NULL) != ESP_OK) {
            Serial.println("ERROR: Failed to install custom 32-bit I2S driver!");
            return false;
        }
        
        i2s_pin_config_t pins = {
            .bck_io_num = bclkPin,
            .ws_io_num = wclkPin,
            .data_out_num = doutPin,
            .data_in_num = I2S_PIN_NO_CHANGE
        };
        if (i2s_set_pin((i2s_port_t)portNo, &pins) != ESP_OK) {
            Serial.println("ERROR: Failed to set custom I2S pins!");
            return false;
        }
        
        Serial.println("[I2S] Custom 32-bit slot width driver installed successfully.");
        return true;
    }
    
    virtual bool SetRate(int hz) override {
        currentSampleRate = hz;
        CalculateFilterCoefficients();
        
        // Force clock change using 32-bit bit depth to keep BCLK at 64 fs (no reset to 16-bit slots)
        esp_err_t err = i2s_set_clk((i2s_port_t)portNo, hz, I2S_BITS_PER_SAMPLE_32BIT, I2S_CHANNEL_STEREO);
        if (err != ESP_OK) {
            Serial.printf("ERROR: i2s_set_clk failed: %d\n", err);
            return false;
        }
        return true;
    }
    
    virtual bool ConsumeSample(int16_t sample[2]) override {
        int16_t processed[2];
        switch (currentDspMode) {
            case 1: {
                // 1. Minimal processing: Left channel, scale by 1/4 (divide by 4), NO FLOAT OPERATIONS!
                int16_t val = sample[0] >> 2;
                processed[0] = val;
                processed[1] = val;
                break;
            }
            case 2: {
                // 2. Only scale gain using the currently implemented method
                float x0 = (float)sample[0];
                float scaled = x0 * volumeGain;
                int16_t filtered = (int16_t)constrain(roundf(scaled), -32768, 32767);
                processed[0] = filtered;
                processed[1] = filtered;
                break;
            }
            case 3: {
                // 3. Mix input left and right, and then apply gain
                float x0 = (float)((int32_t)sample[0] + sample[1]) / 2.0f;
                float scaled = x0 * volumeGain;
                int16_t filtered = (int16_t)constrain(roundf(scaled), -32768, 32767);
                processed[0] = filtered;
                processed[1] = filtered;
                break;
            }
            case 4:
            default: {
                // 4. Scale gain and apply HP-filter with fixed cutoff 200 Hz
                float x0 = (float)sample[0];
                float y0 = alpha_200hz * (y1_prev + x0 - x0_prev);
                x0_prev = x0;
                y1_prev = y0;
                
                float scaled = y0 * volumeGain;
                int16_t filtered = (int16_t)constrain(roundf(scaled), -32768, 32767);
                processed[0] = filtered;
                processed[1] = filtered;
                break;
            }
        }
        
        // Convert 16-bit stereo samples to 32-bit stereo (MSB aligned)
        uint32_t s32[2];
        s32[0] = (uint32_t)processed[LEFTCHANNEL] << 16;
        s32[1] = (uint32_t)processed[RIGHTCHANNEL] << 16;
        
        size_t written;
        i2s_write((i2s_port_t)portNo, (const char*)s32, sizeof(s32), &written, 0);
        return true;
    }
    
private:
    int currentSampleRate;
    float alpha_200hz = 0.0f;
    float volumeGain = 0.1f;
    
    // Previous sample variables (history) for floating-point high-pass
    float x0_prev = 0.0f;
    float y1_prev = 0.0f;
    
    void CalculateFilterCoefficients() {
        float dt = 1.0f / currentSampleRate;
        float RC = 1.0f / (2.0f * PI * 200.0f); // Fixed 200 Hz
        alpha_200hz = RC / (RC + dt);
    }
};

// Audio Components
AudioGeneratorMP3 *mp3 = nullptr;
AudioFileSourceLittleFS *fileSource = nullptr;
AudioFileSourceBuffer *buff = nullptr;
FilteredAudioOutputI2S *out = nullptr;

// Test Tone Components
AudioGeneratorWAV *wavGen = nullptr;
EndlessSineSource *sineSource = nullptr;

// Potentiometer reading variables
float smoothedFreqX = 0.0f;
float smoothedVolY = 0.0f;
const float emaAlpha = 0.02f; // Smooth out ADC noise
volatile int lastRawFreq = 0;
volatile int lastRawVol = 0;

void readPotentiometers() {
    lastRawFreq = analogRead(D1);
    lastRawVol  = analogRead(D8);
    
    float x = (float)lastRawFreq / 4095.0f;
    float y = (float)lastRawVol / 4095.0f;
    
    // Exponential Moving Average filter
    smoothedFreqX = (emaAlpha * x) + ((1.0f - emaAlpha) * smoothedFreqX);
    smoothedVolY = (emaAlpha * y) + ((1.0f - emaAlpha) * smoothedVolY);
    
    // 1. Map Volume pot (D8) logarithmically (1% to 100% -> 0.01 to 0.5 gain)
    if (smoothedVolY < 0.01f) {
        targetVolume = 0.0f; // Mute
    } else {
        float z = (smoothedVolY - 0.01f) / 0.99f;
        targetVolume = 0.01f * powf(50.0f, z);
    }
    if (out) {
        out->SetVolumeGain(targetVolume);
    }
    
    // 2. Map D1 potentiometer to DSP Mode (1 to 4 linearly)
    int mode = (int)(smoothedFreqX * 4.0f) + 1;
    if (mode < 1) mode = 1;
    if (mode > 4) mode = 4;
    currentDspMode = mode;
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
    
    // Power on the TPA3118 amplifier
    digitalWrite(AMP_SD_PIN, HIGH);
    delay(10);
    
    Serial.println("[Playback] Starting continuous sine wave generator...");
    out->SetVolume(128); // Force gain = 1.0f in our custom class
    wavGen->begin(sineSource, out);
    delay(50);
    printI2SRegisters();
}

// Sound library catalog
std::vector<String> mp3Files;
uint32_t playStartTime = 0;

// SX1262 LoRa module connections (NSS, DIO1, NRST, BUSY)
SX1262 radio = new Module(41, 39, 42, 40);

// WiFi OTA Server
WebServer server(80);
bool otaModeActive = false;
uint32_t otaStartTime = 0;

// Elegant HTML Upload Portal String (Stored in Flash memory)
const char* indexHtml PROGMEM = 
"<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width, initial-scale=1'>"
"<title>forestChirp Node Update</title>"
"<style>"
"body { background: #121212; color: #e0e0e0; font-family: 'Segoe UI', sans-serif; display: flex; justify-content: center; align-items: center; height: 100vh; margin: 0; }"
".card { background: rgba(255, 255, 255, 0.05); backdrop-filter: blur(10px); border-radius: 16px; padding: 30px; box-shadow: 0 8px 32px 0 rgba(0, 0, 0, 0.37); border: 1px solid rgba(255, 255, 255, 0.1); width: 350px; text-align: center; }"
"h2 { color: #4caf50; margin-bottom: 20px; }"
"input[type=file] { display: none; }"
".btn { display: inline-block; background: #4caf50; color: white; padding: 12px 24px; border-radius: 8px; cursor: pointer; font-weight: bold; transition: background 0.3s; margin: 10px 0; border: none; width: 100%; box-sizing: border-box; }"
".btn:hover { background: #45a049; }"
".file-label { display: block; background: rgba(255, 255, 255, 0.1); border: 2px dashed rgba(255, 255, 255, 0.2); padding: 20px; border-radius: 8px; cursor: pointer; margin-bottom: 15px; }"
".progress-bar { width: 100%; background: rgba(255, 255, 255, 0.1); border-radius: 8px; height: 12px; margin-top: 15px; display: none; overflow: hidden; }"
".progress-fill { height: 100%; background: #4caf50; width: 0%; transition: width 0.1s; }"
"#status { margin-top: 15px; font-weight: bold; }"
"</style></head><body>"
"<div class='card'>"
"<h2>forestChirp OTA</h2>"
"<div id='form-container'>"
"<form method='POST' action='/update' enctype='multipart/form-data' id='upload-form'>"
"<label class='file-label' for='file-input'>"
"<span id='file-name'>Choose File (.bin)</span>"
"<input type='file' name='update' id='file-input' accept='.bin' required>"
"</label>"
"<button type='submit' class='btn'>Upload Package</button>"
"</form>"
"<div class='progress-bar' id='prg-bar'><div class='progress-fill' id='prg-fill'></div></div>"
"<div id='status'></div>"
"</div>"
"</div>"
"<script>"
"const fileInput = document.getElementById('file-input');"
"const fileName = document.getElementById('file-name');"
"fileInput.addEventListener('change', () => {"
"  fileName.textContent = fileInput.files[0] ? fileInput.files[0].name : 'Choose File (.bin)';"
"});"
"const form = document.getElementById('upload-form');"
"form.addEventListener('submit', e => {"
"  e.preventDefault();"
"  const formData = new FormData(form);"
"  const xhr = new XMLHttpRequest();"
"  xhr.open('POST', '/update', true);"
"  xhr.upload.addEventListener('progress', e => {"
"    if (e.lengthComputable) {"
"      document.getElementById('prg-bar').style.display = 'block';"
"      const percent = Math.round((e.loaded / e.total) * 100);"
"      document.getElementById('prg-fill').style.width = percent + '%';"
"      document.getElementById('status').textContent = 'Uploading: ' + percent + '%';"
"    }"
"  });"
"  xhr.onload = () => {"
"    if (xhr.status == 200) {"
"      document.getElementById('status').textContent = 'Success! Rebooting...';"
"      document.getElementById('status').style.color = '#4caf50';"
"    } else {"
"      document.getElementById('status').textContent = 'Failed: ' + xhr.responseText;"
"      document.getElementById('status').style.color = '#f44336';"
"    }"
"  };"
"  xhr.send(formData);"
"});"
"</script></body></html>";

// Forward declarations
void goToSleep();
void scanSoundFiles();
void playRandomSound();
float readBatteryVoltage();
float readCPUTemperature();

// Read CPU Temperature from internal sensor
float readCPUTemperature() {
  float tsens_value = 0.0f;
  esp_err_t res = temp_sensor_read_celsius(&tsens_value);
  if (res == ESP_OK) {
    return tsens_value;
  }
  return -999.0f;
}

// Read battery voltage using calibrated ADC and divider ratio
float readBatteryVoltage() {
  // Configure attenuation on the pin (allows reading up to ~3.1V)
  analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
  
  uint16_t rawADC = analogRead(BATTERY_ADC_PIN);
  
  // Apply linear regression calibration (13V outlier and 14V overflow omitted):
  // y = 0.00355580 * x + 0.38994660
  float batteryVoltage = (0.00355580f * rawADC) + 0.38994660f;
  
  // Classify SOC regions for 3S Li-ion battery pack
  const char* socRegion = "UNKNOWN";
  if (batteryVoltage >= 11.70f) {
    socRegion = "HIGH";
  } else if (batteryVoltage >= 11.10f) {
    socRegion = "MEDIUM";
  } else if (batteryVoltage >= 9.00f) {
    socRegion = "LOW";
  } else {
    socRegion = "CRITICAL";
  }
  
  // Keep internal ESP32 calibration for reference comparison
  uint32_t pinVoltageMV = analogReadMilliVolts(BATTERY_ADC_PIN);
  
  Serial.printf("[Battery] Raw ADC: %u | Calibrated: %.3f V | SOC: %s | ESP32-Cal: %u mV (Calculated: %.2f V)\n", 
                rawADC, batteryVoltage, socRegion, pinVoltageMV, (pinVoltageMV / 1000.0f) * BATTERY_DIVIDER_RATIO);
  return batteryVoltage;
}


// Initialize WiFi SoftAP and Start HTTP Server for OTA Update
void enterOTAMode() {
  otaModeActive = true;
  otaStartTime = millis();
  
  // Power off LoRa to save power and prevent bus conflicts
  radio.sleep();
  
  // Stop audio decoding
  if (mp3 && mp3->isRunning()) {
    mp3->stop();
  }
  digitalWrite(AMP_SD_PIN, LOW); // Mute amplifier

  Serial.println("[OTA] Starting WiFi SoftAP...");
  WiFi.softAP("forestChirp_OTA", "chirp1234");
  
  IPAddress IP = WiFi.softAPIP();
  Serial.print("[OTA] AP IP Address: ");
  Serial.println(IP);

  // Setup Web Server Endpoints
  server.on("/", HTTP_GET, []() {
    server.send(200, "text/html", indexHtml);
  });

  server.on("/update", HTTP_POST, []() {
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", (Update.hasError()) ? "FAIL" : "OK");
    delay(1000);
    ESP.restart();
  }, []() {
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
      Serial.printf("[OTA] Beginning upload: %s\n", upload.filename.c_str());
      
      // Determine if file is firmware or filesystem image
      int command = U_FLASH;
      if (upload.filename.indexOf("littlefs") >= 0 || upload.filename.indexOf("spiffs") >= 0) {
        command = U_SPIFFS;
        Serial.println("[OTA] Target partition: Filesystem (LittleFS)");
      } else {
        Serial.println("[OTA] Target partition: Firmware (App)");
      }
      
      if (!Update.begin(UPDATE_SIZE_UNKNOWN, command)) {
        Update.printError(Serial);
      }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
      if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
        Update.printError(Serial);
      }
    } else if (upload.status == UPLOAD_FILE_END) {
      if (Update.end(true)) {
        Serial.printf("[OTA] Upload Success: %u bytes. Rebooting...\n", upload.totalSize);
      } else {
        Update.printError(Serial);
      }
    }
  });

  server.begin();
  Serial.println("[OTA] HTTP Server started. Connect to SSID 'forestChirp_OTA' and visit http://192.168.4.1");
}

// Deep sleep transition helper
void goToSleep() {
  Serial.println("[Power] Transitioning to Deep Sleep...");
  
  // Power down amplifier
  digitalWrite(AMP_SD_PIN, LOW);
  
  // Turn off Status LED
  digitalWrite(LED_PIN, LOW);
  
  // Keep Amp Shutdown LOW and hold it during deep sleep.
  gpio_hold_en(GPIO_NUM_3); // D2 / GPIO 3 (AMP_SD_PIN)
  gpio_deep_sleep_hold_en();
  
  // Put LoRa module to sleep
  radio.sleep();

  // 1. Enable Sleep Timer wakeup
  esp_sleep_enable_timer_wakeup(PLAY_INTERVAL * 1000ULL);
  
  // 2. Configure RTC pull-up on Button pin (GPIO 4 / D3) manually (required for ext1 wakeup)
  rtc_gpio_init(GPIO_NUM_4);
  rtc_gpio_set_direction(GPIO_NUM_4, RTC_GPIO_MODE_INPUT_ONLY);
  rtc_gpio_pullup_en(GPIO_NUM_4);
  rtc_gpio_pulldown_dis(GPIO_NUM_4);
  
  // 3. Enable robust EXT1 wakeup on D3 (GPIO 4) LOW transition (safer on ESP32-S3 than ext0)
  esp_sleep_enable_ext1_wakeup(1ULL << GPIO_NUM_4, ESP_EXT1_WAKEUP_ANY_LOW);

  // Print pin states right before sleep
  Serial.println("Pin States right before sleep (1=HIGH, 0=LOW):");
  Serial.print("  D0 (GPIO 1 / Battery Monitor): "); Serial.println(digitalRead(D0));
  Serial.print("  D1 (GPIO 2 / LORA_BUSY):       "); Serial.println(digitalRead(D1));
  Serial.print("  D2 (GPIO 3 / AMP_SD_PIN):      "); Serial.println(digitalRead(AMP_SD_PIN));
  Serial.print("  D3 (GPIO 4 / BUTTON_PIN):      "); Serial.println(digitalRead(BUTTON_PIN));
  Serial.print("  D4 (GPIO 5 / I2S_BCLK):        "); Serial.println(digitalRead(D4));
  Serial.print("  D5 (GPIO 6 / LED_PIN):         "); Serial.println(digitalRead(LED_PIN));
  Serial.print("  D6 (GPIO 43 / POT_VCC_PIN):    "); Serial.println(digitalRead(D6));
  Serial.print("  D7 (GPIO 44 / UNUSED):         "); Serial.println(digitalRead(D7));
  Serial.print("  D9 (GPIO 8 / I2S_DOUT):        "); Serial.println(digitalRead(D9));
  Serial.print("  D10 (GPIO 9 / I2S_LRCK):       "); Serial.println(digitalRead(D10));
  
  Serial.println("[Power] Deep Sleep active. Goodnight. Waiting 5s before shutting down USB...");
  Serial.flush();
  delay(5000); // 5-second delay so logs can flash to Serial Monitor
  
  esp_deep_sleep_start();
}

void scanSoundFiles() {
  mp3Files.clear();
  File root = LittleFS.open("/");
  if (!root) {
    Serial.println("[LittleFS] Failed to open root directory!");
    return;
  }
  
  File file = root.openNextFile();
  while (file) {
    if (!file.isDirectory()) {
      String name = String(file.name());
      if (name.endsWith(".mp3") || name.endsWith(".MP3")) {
        if (!name.startsWith("/")) {
          name = "/" + name;
        }
        mp3Files.push_back(name);
        Serial.print("[Catalog] Found: ");
        Serial.print(name);
        Serial.print(" (");
        Serial.print(file.size());
        Serial.println(" bytes)");
      }
    }
    file = root.openNextFile();
  }
  Serial.print("[Catalog] Scan complete. Total files found: ");
  Serial.println(mp3Files.size());
}

void playSound(const String& targetFile, uint8_t volume = 63) {
  float startTemp = readCPUTemperature();
  Serial.print("[Playback] Triggering: ");
  Serial.print(targetFile);
  if (startTemp > -200.0f) {
    Serial.printf(" | CPU Temp: %.1f C\n", startTemp);
  } else {
    Serial.println();
  }
  
  if (mp3 && mp3->isRunning()) {
    mp3->stop();
  }
  if (buff) {
    delete buff;
    buff = nullptr;
  }
  if (fileSource) {
    delete fileSource;
    fileSource = nullptr;
  }
  
  fileSource = new AudioFileSourceLittleFS(targetFile.c_str());
  
  if (fileSource->isOpen()) {
    Serial.println("[Playback] File opened successfully.");
  } else {
    Serial.println("[Playback] Error: File failed to open!");
    return;
  }
  
  buff = new AudioFileSourceBuffer(fileSource, 4096);
  out->SetVolume(volume);
  
  playStartTime = millis();
  if (mp3->begin(buff, out)) {
    Serial.printf("[Playback] Running at volume: %u\n", volume);
    digitalWrite(LED_PIN, HIGH); // Turn Status LED ON during playback
    
    // Wait for I2S clocks to stabilize and the DAC analog output bias to settle silently (0ms - bypassed)
    // delay(1);
    
    // Enable the audio amplifier
    digitalWrite(AMP_SD_PIN, HIGH);
    delay(50);
    printI2SRegisters();
  } else {
    Serial.println("[Playback] Error: Failed to start MP3 decoder.");
    digitalWrite(AMP_SD_PIN, LOW); // Mute amplifier
  }
}

void playRandomSound() {
  if (mp3Files.empty()) {
    Serial.println("[Playback] No MP3 files in memory!");
    return;
  }
  
  int idx = random(0, mp3Files.size());
  playSound(mp3Files[idx]); // Uses default volume (63 / 25%)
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
  
  // 1. Debounce logic
  if (rawState != lastRawState) {
    lastDebounceTime = millis();
  }
  lastRawState = rawState;
  
  if ((millis() - lastDebounceTime) >= 100) {
    // If the state has been stable for 100ms, update debounced state
    if (rawState != debouncedState) {
      debouncedState = rawState;
      
      if (debouncedState == LOW) {
        // Falling edge (Press)
        buttonPressTime = millis();
        buttonHeldChecked = false;
      } else {
        // Rising edge (Release)
        uint32_t holdDuration = millis() - buttonPressTime;
        if (holdDuration < 3000) {
          buttonClickCount++;
          lastClickTime = millis();
          clickTimerActive = true;
        }
      }
    }
  }
  
  // 2. Active holding check (non-blocking)
  if (debouncedState == LOW && !buttonHeldChecked) {
    if ((millis() - buttonPressTime) >= 3000) {
      buttonHeldChecked = true;
      Serial.println("[Button] Long press detected! Entering OTA Mode.");
      
      // Flash LED rapidly to confirm transition
      for (int i = 0; i < 8; i++) {
        digitalWrite(LED_PIN, HIGH);
        delay(80);
        digitalWrite(LED_PIN, LOW);
        delay(80);
      }
      enterOTAMode();
    }
  }
  
  // 3. Click timeout processor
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
    
    // Clear counts
    buttonClickCount = 0;
    clickTimerActive = false;
  }
}

void checkOtaAndResetTriggers() {
  esp_sleep_wakeup_cause_t wakeup_cause = esp_sleep_get_wakeup_cause();
  
  // Wait a moment for serial connection to stabilize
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
  
  // Print exact pin logic states
  Serial.println("Pin States (HIGH=1, LOW=0):");
  Serial.print("  D0 (GPIO 1 / Battery Monitor): "); Serial.println(digitalRead(D0));
  Serial.print("  D1 (GPIO 2 / LORA_BUSY):       "); Serial.println(digitalRead(D1));
  Serial.print("  D2 (GPIO 3 / AMP_SD_PIN):      "); Serial.println(digitalRead(AMP_SD_PIN));
  Serial.print("  D3 (GPIO 4 / BUTTON_PIN):      "); Serial.println(digitalRead(BUTTON_PIN));
  Serial.print("  D4 (GPIO 5 / I2S_BCLK):        "); Serial.println(digitalRead(D4));
  Serial.print("  D5 (GPIO 6 / LED_PIN):         "); Serial.println(digitalRead(LED_PIN));
  Serial.print("  D6 (GPIO 43 / POT_VCC_PIN):    "); Serial.println(digitalRead(D6));
  Serial.print("  D7 (GPIO 44 / UNUSED):         "); Serial.println(digitalRead(D7));
  Serial.print("  D9 (GPIO 8 / I2S_DOUT):        "); Serial.println(digitalRead(D9));
  Serial.print("  D10 (GPIO 9 / I2S_LRCK):       "); Serial.println(digitalRead(D10));
  Serial.println("--------------------------------\n");
  Serial.flush();
  
  bool buttonState = (digitalRead(BUTTON_PIN) == LOW);
  
  if (wakeup_cause == ESP_SLEEP_WAKEUP_EXT0 || wakeup_cause == ESP_SLEEP_WAKEUP_EXT1 || buttonState) {
    Serial.println("[Button] Boot/Wakeup triggered by Button.");
    playRandomSound();
  } else {
    // Woken up by Timer: Play a random sound, then go to sleep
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

  // Initialize on-board temperature sensor (ESP-IDF 4.x API)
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

  // Initialize Random Seed using internal ESP entropy
  randomSeed(esp_random());

  // Release deep sleep hold configurations and restore button pin to digital mode
  gpio_hold_dis(GPIO_NUM_3); // D2 / GPIO 3 (AMP_SD_PIN)
  rtc_gpio_deinit(GPIO_NUM_4); // D3 / GPIO 4 (BUTTON_PIN)

  // Configure Status LED initially
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW); // LED OFF initially

  // Initialize LoRa is disabled to free ADC pins D8, D9, D10 for potentiometers
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  Serial.println("[LoRa] SX1262 LoRa module disabled. D8/D9/D10 pins freed.");

  // Re-configure BUTTON_PIN (D3 / GPIO 4) as input-pullup to release it from SPI NSS control
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  buttonLastState = digitalRead(BUTTON_PIN);
  lastRawState = buttonLastState;
  debouncedState = buttonLastState;
  if (buttonLastState == LOW) {
    buttonPressTime = millis();
  }

  // Now configure AMP_SD_PIN as output and mute the amplifier
  pinMode(AMP_SD_PIN, OUTPUT);
  digitalWrite(AMP_SD_PIN, LOW); // Mute/sleep amplifier initially

  // Mount LittleFS filesystem
  Serial.print("[LittleFS] Mounting... ");
  if (!LittleFS.begin(false)) {
    Serial.println("failed! Format and retry...");
    LittleFS.begin(true);
  } else {
    Serial.println("mounted.");
  }
  
  // Scan sounds in storage
  scanSoundFiles();

  // Setup I2S Audio Pipeline
  audioLogger = &Serial;
  out = new FilteredAudioOutputI2S();
  out->SetHighPassCutoff(HIGH_PASS_FREQ);
  out->SetPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  mp3 = new AudioGeneratorMP3();

  // Handle wake-up logic, button states, and OTA mode triggers
  checkOtaAndResetTriggers();
  
  // Initialize Potentiometer ADC input pins
  pinMode(D1, INPUT);
  pinMode(D8, INPUT);
  
  // Configure D6 as a virtual 3.3V power source for the potentiometers
  pinMode(POT_VCC_PIN, OUTPUT);
  digitalWrite(POT_VCC_PIN, HIGH);
}

// Non-blocking timer for active debugging playback
unsigned long lastPlaybackTime = 0;

void loop() {
  // If OTA Mode is active, service client web requests and breathe the LED
  if (otaModeActive) {
    server.handleClient();
    
    // Status LED Breathing pattern during OTA mode
    float val = (exp(sin(millis()/2000.0*PI)) - 0.36787944)*108.0;
    analogWrite(LED_PIN, val);
    
    // Safety timeout: Reset and sleep if no activity for 15 minutes
    if (millis() - otaStartTime > OTA_TIMEOUT) {
      Serial.println("[OTA] Inactivity timeout. Rebooting to normal mode.");
      ESP.restart();
    }
    return;
  }

  // Poll button state (to process clicks and holds)
  handleButton();

  // Read potentiometers to update dynamic volume and HPF cutoff
  readPotentiometers();

  // Feed the WAV generator (test tone) if running
  if (wavGen && wavGen->isRunning()) {
    if (!wavGen->loop()) {
      Serial.println("[Playback] Test tone finished.");
      wavGen->stop();
      digitalWrite(AMP_SD_PIN, LOW); // Mute/sleep amplifier
      digitalWrite(LED_PIN, LOW);
    }
  }

  // Feed the MP3 decoder if running
  if (mp3 && mp3->isRunning()) {
    if (!mp3->loop()) {
      Serial.println("[Playback] Decoder finished. Flushing I2S with silence before shutdown...");
      
      // Mute/shutdown the amplifier immediately (while DAC is still active and clocked)
      digitalWrite(AMP_SD_PIN, LOW);
      
      // Feed silence for 5000 samples to let the amplifier fully shut down before clocks stop
      int16_t silentSample[2] = {0, 0};
      for (int i = 0; i < 5000; i++) {
        out->ConsumeSample(silentSample);
      }
      
      // Finally, stop the MP3 decoder and turn off I2S clocks
      mp3->stop();
      digitalWrite(LED_PIN, LOW);    // Turn Status LED OFF when done
      float endTemp = readCPUTemperature();
      Serial.print("[Playback] Finished playing. Duration: ");
      Serial.print(millis() - playStartTime);
      if (endTemp > -200.0f) {
        Serial.printf(" ms | CPU Temp: %.1f C\n", endTemp);
      } else {
        Serial.println(" ms");
      }
      
      lastPlaybackTime = millis(); // Reset timer after playback finishes
    }
  }

  // Print diagnostic status to Serial Monitor every 1000 ms
  static unsigned long lastDebugPrint = 0;
  if (millis() - lastDebugPrint > 1000) {
    lastDebugPrint = millis();
    float curTemp = readCPUTemperature();
    Serial.printf("[System] DSP Mode: %d | Volume Gain: %.4f | Bat: %.2f V | CPU: %.1f C\n",
                  currentDspMode, targetVolume, readBatteryVoltage(), curTemp);
  }
}
