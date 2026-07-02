#include <Arduino.h>
#include <LittleFS.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>
#include <RadioLib.h>
#include "forest_protocol.h"
#include <vector>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>

// ESP32-S3 Pin Definitions (Seeed Studio XIAO ESP32-S3 Pinout)
#define I2S_BCLK      D4  // GPIO 5 (Silkscreen D4)
#define I2S_LRCK      D5  // GPIO 6 (Silkscreen D5)
#define I2S_DOUT      D6  // GPIO 43 (Silkscreen D6)
#define AMP_SD_PIN    D3  // GPIO 4 (Silkscreen D3)

// LED-Button Pin Definitions
#define BUTTON_PIN    D1  // GPIO 2 (Silkscreen D1) - Active-LOW (Internal pull-up)
#define LED_PIN       D2  // GPIO 3 (Silkscreen D2) - Active-HIGH Status LED
#define BATTERY_ADC_PIN D0 // GPIO 1 (Silkscreen D0) - Analog input for battery voltage divider

// Configuration Parameters
#define HIGH_PASS_FREQ  150.0f  // Configurable digital high-pass filter cutoff in Hz
#define PLAY_INTERVAL   60000   // Sleep interval between playbacks (1 minute in ms)
#define OTA_TIMEOUT     900000  // OTA mode inactive timeout (15 minutes in ms)

// Battery Divider Constants
#define BATTERY_R1      1000000.0f  // 1M Ohm high-side resistor
#define BATTERY_R2      220000.0f   // 220k Ohm low-side resistor
#define BATTERY_DIVIDER_RATIO ((BATTERY_R1 + BATTERY_R2) / BATTERY_R2) // 5.545 ratio

// Custom Audio Output Class for Downmixing and Digital High-Pass Filtering
class FilteredAudioOutputI2S : public AudioOutputI2S {
public:
    FilteredAudioOutputI2S() : AudioOutputI2S() {
        cutoffFrequency = HIGH_PASS_FREQ;
        currentSampleRate = 44100; // Fallback default
        CalculateFilterCoefficients();
        SetVolume(63); // Default to 25% volume (63)
    }
    
    void SetHighPassCutoff(float cutoffHz) {
        cutoffFrequency = cutoffHz;
        CalculateFilterCoefficients();
    }

    void SetVolume(uint8_t vol) {
        if (vol == 0) {
            volumeGain = 0.0f;
        } else {
            // Map 1..255 to -50.8 dB .. 0 dB in steps of 0.2 dB
            float db = (vol - 255) * 0.2f;
            volumeGain = pow(10.0f, db / 20.0f);
        }
    }
    
    virtual bool SetRate(int hz) override {
        currentSampleRate = hz;
        CalculateFilterCoefficients();
        return AudioOutputI2S::SetRate(hz);
    }
    
    virtual bool ConsumeSample(int16_t sample[2]) override {
        // 1. Mono downmixing: average Left and Right channels
        int32_t mixed = (int32_t(sample[0]) + sample[1]) / 2;
        
        // 2. First-order High-Pass Filter: y[n] = alpha * (y[n-1] + x[n] - x[n-1])
        float x0 = mixed;
        float y0 = alpha * (y1_prev + x0 - x0_prev);
        x0_prev = x0;
        y1_prev = y0;
        
        // 3. Apply software volume gain
        float scaled = y0 * volumeGain;
        
        // Clamp output to valid 16-bit range
        int16_t filtered = (int16_t)constrain(scaled, -32768, 32767);
        
        // 4. Output the mixed, filtered mono sample to both channels
        sample[0] = filtered;
        sample[1] = filtered;
        
        return AudioOutputI2S::ConsumeSample(sample);
    }
    
private:
    float cutoffFrequency;
    int currentSampleRate;
    float alpha;
    float volumeGain;
    
    // Previous sample variables (history) for high-pass difference equation
    float x0_prev = 0.0f;
    float y1_prev = 0.0f;
    
    void CalculateFilterCoefficients() {
        float dt = 1.0f / currentSampleRate;
        float RC = 1.0f / (2.0f * PI * cutoffFrequency);
        alpha = RC / (RC + dt);
    }
};

// Audio Components
AudioGeneratorMP3 *mp3 = nullptr;
AudioFileSourceLittleFS *fileSource = nullptr;
FilteredAudioOutputI2S *out = nullptr;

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

// Read battery voltage using calibrated ADC and divider ratio
float readBatteryVoltage() {
  // Configure attenuation on the pin (allows reading up to ~3.1V)
  analogSetPinAttenuation(BATTERY_ADC_PIN, ADC_11db);
  
  // Read using internal ESP calibration table to translate directly to millivolts
  uint32_t pinVoltageMV = analogReadMilliVolts(BATTERY_ADC_PIN);
  
  // Scale back to real battery voltage
  float batteryVoltage = (pinVoltageMV / 1000.0f) * BATTERY_DIVIDER_RATIO;
  
  Serial.printf("[Battery] ADC Pin: %u mV | Calculated Battery: %.2f V\n", pinVoltageMV, batteryVoltage);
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
  
  // Put LoRa module to sleep
  radio.sleep();

  // 1. Enable Sleep Timer wakeup
  esp_sleep_enable_timer_wakeup(PLAY_INTERVAL * 1000ULL);
  
  // 2. Enable Button wakeup (GPIO 2 / D1) on LOW transition
  esp_sleep_enable_ext0_wakeup(GPIO_NUM_2, 0); // 0 = LOW
  
  // 3. Enable LoRa DIO1 wakeup (GPIO 39 / D11) on HIGH transition
  esp_sleep_enable_ext1_wakeup(1ULL << GPIO_NUM_39, ESP_EXT1_WAKEUP_ANY_HIGH);

  Serial.println("[Power] Deep Sleep active. Goodnight.");
  Serial.flush();
  delay(10);
  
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
  Serial.print("[Playback] Triggering: ");
  Serial.println(targetFile);
  
  if (mp3 && mp3->isRunning()) {
    mp3->stop();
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
  
  // Set software volume gain
  out->SetVolume(volume);
  
  // Power on/enable the audio amplifier (pull SD high)
  digitalWrite(AMP_SD_PIN, HIGH);
  delay(15); // Wait 15ms for amplifier biasing to prevent "pop" sound
  
  playStartTime = millis();
  if (mp3->begin(fileSource, out)) {
    Serial.printf("[Playback] Running at volume: %u\n", volume);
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

// Check if we booted up from button and handle double click reset or long press OTA
void checkOtaAndResetTriggers() {
  esp_sleep_wakeup_cause_t wakeup_cause = esp_sleep_get_wakeup_cause();
  
  // Read initial state of the button
  bool buttonState = (digitalRead(BUTTON_PIN) == LOW);
  
  if (wakeup_cause == ESP_SLEEP_WAKEUP_EXT0 || buttonState) {
    Serial.println("[Button] Wakeup/Boot button press detected. Checking hold time...");
    
    // Light LED solid to show we are evaluating button
    digitalWrite(LED_PIN, HIGH);
    
    uint32_t pressStart = millis();
    bool isHeld = true;
    
    while (millis() - pressStart < 3000) {
      if (digitalRead(BUTTON_PIN) == HIGH) {
        isHeld = false;
        break;
      }
      delay(30);
    }
    
    if (isHeld) {
      Serial.println("[Button] Long press (3s+) detected! Triggering OTA Mode.");
      // Flash LED rapidly to confirm transition
      for (int i = 0; i < 8; i++) {
        digitalWrite(LED_PIN, !digitalRead(LED_PIN));
        delay(80);
      }
      enterOTAMode();
    } else {
      // Short press: Read battery voltage and display status through LED
      Serial.println("[Button] Short press detected. Reading battery voltage...");
      float volts = readBatteryVoltage();
      
      if (volts >= 11.4f) {
        // Battery Healthy (>3.8V/cell): 3 slow blinks
        Serial.println("[Status] Battery healthy. Blinking 3 times.");
        for (int i = 0; i < 3; i++) {
          digitalWrite(LED_PIN, HIGH);
          delay(200);
          digitalWrite(LED_PIN, LOW);
          delay(200);
        }
      } else if (volts >= 10.5f) {
        // Battery Warning (3.5V - 3.8V/cell): 2 medium blinks
        Serial.println("[Status] Battery moderate. Blinking 2 times.");
        for (int i = 0; i < 2; i++) {
          digitalWrite(LED_PIN, HIGH);
          delay(150);
          digitalWrite(LED_PIN, LOW);
          delay(150);
        }
      } else {
        // Battery Critical (<3.5V/cell): 10 rapid flashes
        Serial.println("[Status] Battery CRITICAL! Rapid flashing warning...");
        for (int i = 0; i < 10; i++) {
          digitalWrite(LED_PIN, HIGH);
          delay(80);
          digitalWrite(LED_PIN, LOW);
          delay(80);
        }
      }
      
      // Check if button is pressed rapidly 3 times for a Soft-Reset
      uint32_t trackingStart = millis();
      int clickCount = 1;
      bool lastState = HIGH;
      
      while (millis() - trackingStart < 1500) {
        bool curState = digitalRead(BUTTON_PIN);
        if (curState == LOW && lastState == HIGH) {
          clickCount++;
          // Blink LED on each registration click
          digitalWrite(LED_PIN, HIGH);
          delay(40);
          digitalWrite(LED_PIN, LOW);
          Serial.printf("[Button] Rapid click #%d registered\n", clickCount);
        }
        lastState = curState;
        delay(20);
      }
      
      if (clickCount >= 3) {
        Serial.println("[Button] Rapid triple-click! Resetting ESP32...");
        for (int i = 0; i < 6; i++) {
          digitalWrite(LED_PIN, HIGH);
          delay(50);
          digitalWrite(LED_PIN, LOW);
          delay(50);
        }
        ESP.restart();
      } else {
        // Trigger manual audio playback and then deep sleep when done
        playRandomSound();
      }
    }
  } else {
    // Woken up by Timer: Play a random sound, then go to sleep
    Serial.println("[System] Timer wakeup. Triggering playback...");
    playRandomSound();
  }
}

void setup() {
  Serial.begin(115200);
  uint32_t start = millis();
  while (!Serial && (millis() - start < 3000));
  
  Serial.println("\n=========================================");
  Serial.println("forestChirp Node - Active Power-Managed Firmware");
  Serial.println("=========================================");

  // Initialize Random Seed using internal ESP entropy
  randomSeed(esp_random());

  // Setup I/O Pin Modes
  pinMode(AMP_SD_PIN, OUTPUT);
  digitalWrite(AMP_SD_PIN, LOW); // Mute/sleep amplifier initially
  
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW); // LED OFF initially
  
  pinMode(BUTTON_PIN, INPUT_PULLUP);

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

  // Initialize LoRa
  Serial.print("[LoRa] Initializing SX1262... ");
  int state = radio.begin(LORA_FREQ, LORA_BW, LORA_SF, LORA_CR, LORA_SYNC_WORD, LORA_POWER, LORA_PREAMBLE);
  if (state == RADIOLIB_ERR_NONE) {
    Serial.println("success!");
    radio.setNodeAddress(2); // Example Follower ID
    radio.setBroadcastAddress(NODE_ID_BROADCAST);
  } else {
    Serial.print("failed, code ");
    Serial.println(state);
  }

  // Handle wake-up logic, button states, and OTA mode triggers
  checkOtaAndResetTriggers();
}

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

  // Feed the MP3 decoder if running
  if (mp3 && mp3->isRunning()) {
    if (!mp3->loop()) {
      mp3->stop();
      digitalWrite(AMP_SD_PIN, LOW); // Mute amplifier when done
      Serial.print("[Playback] Finished playing. Duration: ");
      Serial.print(millis() - playStartTime);
      Serial.println(" ms");
      
      // Audio is complete, go back to deep sleep
      goToSleep();
    }
  } else {
    // If not running and not in OTA mode, we should go back to sleep immediately
    goToSleep();
  }
}
