// ForestChirp main module
// Borderland art project 2026
// Stefan Skoog

// ------------------- Includes ------------------- //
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
#include "file_storage.h"
#include "ota.h"
#include "adc.h"
#include "leds_buttons.h"

#include "time_sync_lora.h"
#include "audio_utils.h"
#include "scheduler.h"
#include <WiFi.h>
#if (ENABLE_DLNA == 1)
#include "dlna_renderer.h"
#endif
#include "wifi_credentials.h"

// ------------------- Global variables ------------------- //
// Potentiometer connection flags (auto-detected at boot)
bool pot2Connected = false;

// Initialization status flags (diagnostics printed in Welcome message)
bool tempSensorOk = false;
bool loraInitOk = false;
bool fileSystemOk = false;

// Init-sound flags, to queue them in the right order at bootup
bool playInitSound = false;
bool playBatterySound = false;

// Saved boot/reset states for deferred diagnostic reporting
esp_sleep_wakeup_cause_t bootWakeupCause;
esp_reset_reason_t bootResetReason;
bool bootTriggeredByButton = false;

// DSP Mode state: Controls behavior of 'ConsumeSample'
// 0 = Only existing HP-filter and gain (Bypass/Baseline)
// 1 = Mono Hilbert dry/wet mix: DQS + DFS (Distributed Chorus)
// 2 = Mono Hilbert DQS + LFO primes (Spatial Rotary)
// 3 = Mono Hilbert DFS stepped (Fractional Heterodyning)
// 4 = Stereo Hilbert Mid + Side + Hyper-Envelope + Chorusing
volatile int currentDspMode = 2; // Default to Mode 0 (only existing HP-filter and gain)
#if (ENABLE_DLNA == 1)
volatile PlaybackMode currentPlaybackMode = PLAYBACK_MODE_DLNA;
#else
volatile PlaybackMode currentPlaybackMode = PLAYBACK_MODE_LORA;
#endif
// Class for dummy output (when no audio sink is connected)
class NullPrint : public Print {
public:
    size_t write(uint8_t c) override { return 1; }
    size_t write(const uint8_t *buffer, size_t size) override { return size; }
};
static NullPrint nullPrint;

// Node spatial configurations array for LoRa broadcasts
TimeSyncLoRa::NodeConfig targetNodeConfigs[5] = {
  {255, 0, 0, 0},         // Node A (Master)
  {255, 0, 0, 0},         // Dummy
  {255, 0, 0, 0},         // Dummy
  {255, 0, 0, 0},         // Dummy
  {255, 0, 0, 0}          // Dummy
};

// Forward declarations
void goToSleep();
void printPinStatus();
void checkSerialConnectionState();
void handleSerialCommands();
void printStatusSerial();
void printWelcomeMessage();
void printResetStatus();
void applyADCvalues();
void enterLightSleepIfNeeded();
void setPlaybackMode(PlaybackMode mode);

// Global playback and timing variables (moved to top for scope visibility)
volatile uint32_t scheduledPlayTime = 0;
//volatile bool playScheduled = false;
char scheduledPlayFile[64] = {0};
void task_lora(void *pvParameters);
void task_main(void *pvParameters);
void task_audio(void *pvParameters);

// WiFi WebServer instance
WebServer server(80);

#if (ENABLE_DLNA == 1)
bool dlnaModeActive = false;
#else
const bool dlnaModeActive = false;
#endif


// ------------------- Task definitions ------------------- //

// Lora task (Core 0)
void task_lora(void *pvParameters) {
  for (;;) {
    if (currentPlaybackMode == PLAYBACK_MODE_LORA && TimeSyncLoRa::radioMode != 0) {
      TimeSyncLoRa::update();
    }
    vTaskDelay(5); // Yield for 2 tick to prevent CPU starvation on Core 0
  }
}

// Buttons and LEDs task (Core 1)
void task_buttons_leds(void *pvParameters) {
  TickType_t xLastWakeTime = xTaskGetTickCount();
  const TickType_t xFrequency = pdMS_TO_TICKS(1000 / ADC_TASK_FREQ_HZ);
  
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


// ------------------- DLNA/Playback Mode functions ------------------- //
void setPlaybackMode(PlaybackMode mode) {
  if (currentPlaybackMode == mode) return;
  
  PlaybackMode oldMode = currentPlaybackMode;
  currentPlaybackMode = mode;
  
  Serial.printf("\n[Mode] Changing Playback Mode: %d -> %d\n", (int)oldMode, (int)mode);
  
  // 1. Clean up old mode
#if (ENABLE_DLNA == 1)
  if (oldMode == PLAYBACK_MODE_DLNA) {
    dlnaRenderer.end();
    server.stop();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    Serial.println("[Mode] WiFi turned off.");
    dlnaModeActive = false;
    setWioLedMode(LED_MODE_OFF);
  } else 
#endif
  if (oldMode == PLAYBACK_MODE_LORA) {
    // Stop LoRa radio task update loop and place module in sleep
    TimeSyncLoRa::radioMode = 0;
    TimeSyncLoRa::sleep();
    Serial.println("[Mode] LoRa radio placed in sleep.");
  }
  
  // 2. Initialize new mode
  if (mode == PLAYBACK_MODE_LOCAL) {
    WiFi.mode(WIFI_OFF);
    TimeSyncLoRa::radioMode = 0;
    TimeSyncLoRa::sleep();
    Serial.println("[Mode] Local Mode enabled (WiFi & LoRa OFF).");
  }
  else if (mode == PLAYBACK_MODE_LORA) {
    WiFi.mode(WIFI_OFF);
    TimeSyncLoRa::wakeup();
    Serial.println("[Mode] LoRa Mode re-enabled.");
  }
#if (ENABLE_DLNA == 1)
  else if (mode == PLAYBACK_MODE_DLNA) {
    // Put LoRa to sleep
    TimeSyncLoRa::radioMode = 0;
    TimeSyncLoRa::sleep();
    Serial.println("[Mode] LoRa radio placed in sleep.");
    
    // Connect to WiFi
    WiFi.mode(WIFI_STA);
    bool connected = false;
    for (size_t i = 0; i < wifiNetworkCount; i++) {
      Serial.printf("[WiFi] Connecting to SSID: %s...\n", wifiNetworks[i].ssid);
      WiFi.begin(wifiNetworks[i].ssid, wifiNetworks[i].password);
      
      unsigned long start = millis();
      while (WiFi.status() != WL_CONNECTED && (millis() - start < 8000)) {
        digitalWrite(LED_PIN, !digitalRead(LED_PIN)); // Flash LED during connection
        vTaskDelay(pdMS_TO_TICKS(300));
      }
      
      if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("[WiFi] Connected successfully. IP Address: %s\n", WiFi.localIP().toString().c_str());
        connected = true;
        break;
      }
    }
    
    if (connected) {
      WiFi.setSleep(false); // Disable modem sleep to ensure reliable SSDP multicast discovery
      playSound("WiFi_connected.mp3");
      vTaskDelay(pdMS_TO_TICKS(1500)); // Allow WiFi sound to play before starting DLNA
      
      dlnaModeActive = true;
      setWioLedMode(LED_MODE_ON);
      
      // Start DLNA renderer SOAP mappings and HTTP server
      if (dlnaRenderer.begin(&server)) {
        playSound("UPNP_ok.mp3");
      }
      server.begin();
    } else {
      Serial.println("[WiFi] Connection failed to all networks. Reverting to LoRa.");
      WiFi.mode(WIFI_OFF);
      currentPlaybackMode = PLAYBACK_MODE_LORA;
      TimeSyncLoRa::wakeup();
      playSound("radio_failed.mp3");
    }
  }
#endif
}

void toggleDlnaMode() {
#if (ENABLE_DLNA == 1)
  if (currentPlaybackMode == PLAYBACK_MODE_DLNA) {
    setPlaybackMode(PLAYBACK_MODE_LORA);
  } else {
    setPlaybackMode(PLAYBACK_MODE_DLNA);
  }
#endif
}


// task_audio --> See audio_utils.cpp


void loop() {
  // Free the default Arduino loop task immediately, as we run our own custom main_loop_task
  vTaskDelete(NULL);
}


void task_main(void *pvParameters) {
  for (;;) {
    // 1: DLNA Media Renderer Processing: Handle WiFi and UPnP requests if active
#if (ENABLE_DLNA == 1)
    if (dlnaModeActive) {
      server.handleClient();
      dlnaRenderer.loop();
    }
#endif

    // 2: Serial Port Detection: Detect dynamic USB CDC connect events to re-print diagnostics
    checkSerialConnectionState();

    // 3: Serial CLI Command Processor: Handle user configuration and diagnostic CLI commands
    handleSerialCommands();

    // 4: OTA Firmware Bypass: If OTA update is active, yield control to the WebServer and bypass main loop
    if (otaModeActive) {
      handleOTAServer();
      checkOtaTimeout();
      vTaskDelay(pdMS_TO_TICKS(1));
      continue;
    }

    // 5: Potentiometer mapping: Map ADC readings to DQS/DFS settings
    applyADCvalues();

    // 6: Volume Gain Update: Apply the latest log-scaled potentiometer level to the physical I2S output driver
    if (audioOut) {
      audioOut->SetVolumeGain( getTargetVolume_log() );
    }

    // 7: Startup Sequence Tracking: Play init sounds in the right order, and only once.
    if (currentPlaybackState == AUDIO_IDLE) {
      // If no sound is playing...
      if ( playInitSound ) {
        // This flag is set in setup()
        playRandomAudioFile( SYSTEM_SOUND_INIT);
        playInitSound = false; // Don't play it again
        playBatterySound = true;  // Play this one after init-sound
      } 
      if (playBatterySound) {
        playBatterySound = false;  // Don't play it again
        float voltage = getVbat();
        const char* level = getBatteryChargeLevel();
        Serial.printf("[System] Battery voltage after init: %.3f V (%s).\n", voltage, level);
        if (strcmp(level, "HIGH") == 0) {
          playRandomAudioFile( SYSTEM_SOUND_BAT_HIGH );
        } else if (strcmp(level, "LOW") == 0) {
          playRandomAudioFile( SYSTEM_SOUND_BAT_LOW );
        } else {
          playRandomAudioFile( SYSTEM_SOUND_BAT_MEDIUM );
        }
      }
    }
    
   
    // 9: LoRa Scheduled Playback: Check for synchronized playback time markers sent over LoRa
    if (TimeSyncLoRa::radioMode != 0) {
      char triggerFile[32] = {0};
      uint32_t triggerTime = 0;
      bool hasTrigger = false;
      
      hasTrigger = TimeSyncLoRa::checkPlayTrigger(triggerFile, triggerTime);

      // If a new trigger arrives, register the target file and network playback time
      if (hasTrigger) {
        Serial.printf("[Sync] Scheduled playback of %s at local time: %u (now: %u, delta: %d ms)\n", 
                      triggerFile, triggerTime, millis(), (int32_t)(triggerTime - millis()));
        
        // Stop current playback and prepare the state machine for the scheduled playback
        stopAudioStreams();
        playScheduledSound(triggerFile, triggerTime);
      }
    }

    // 10: Play confirmation tone once synchronized (deferred from Core 0 to Core 1)
    if (TimeSyncLoRa::pendingSyncOkSound) {
      TimeSyncLoRa::pendingSyncOkSound = false;
      if (NODE_ID != NODE_A) {
        // Only play on slave nodes - Master node is always synchronized with itself.
        playRandomAudioFile("radio_ok");
      }
    }

    // 10.5: Handle sync failure transition to low-power IDLE after audio finishes playing
    static uint32_t failedSleepTime = 0;
    if (TimeSyncLoRa::pendingRadioFailedSleep) {
      if (failedSleepTime == 0) {
        failedSleepTime = millis();
      }
      bool isAudioActive = (mp3 && mp3->isRunning()) || (wavGen && wavGen->isRunning());
      if (millis() - failedSleepTime > 500) {
        if (!isAudioActive) {
          TimeSyncLoRa::pendingRadioFailedSleep = false;
          failedSleepTime = 0;
          Serial.println("[LoRa] 'radio_failed.mp3' playback completed. Transitioning to low-power IDLE mode...");
          Serial.flush();
          TimeSyncLoRa::setSystemState(TimeSyncLoRa::SystemState::IDLE, true);
        }
      }
    } else {
      failedSleepTime = 0;
    }

    // 11: Status Indicator: Fast-blink the secondary status LED during active playback
    bool isAudioActive = (mp3 && mp3->isRunning()) || (wavGen && wavGen->isRunning());
    if (isAudioActive) {
      setXiaoLedMode(LED_MODE_BLINK_FAST);
    } else {
      setXiaoLedMode(LED_MODE_OFF);
    }

    // 12: Synchronized 1 Hz Logger: Print the diagnostic table once per master/local second
    static unsigned long lastDebugPrintSecond = 0;
    unsigned long currentSecond = TimeSyncLoRa::isSynced() ? (TimeSyncLoRa::getMasterTime() / 1000) : (millis() / 1000);
    if (currentSecond != lastDebugPrintSecond) {
      lastDebugPrintSecond = currentSecond;
      printStatusSerial();
    }

    // 13: Audio Scheduler: Evaluate active audio schedules on Master
    if (!dlnaModeActive) {
      Scheduler::update();
    }

    // 14: Power Management: Transition node to Wake-on-Radio Light-Sleep mode if inactivity limits allow
    if (currentPlaybackMode == PLAYBACK_MODE_LORA && TimeSyncLoRa::radioMode != 0) {
      enterLightSleepIfNeeded();
    }

    // 14: Rate-limit the main loop to prevent 100% CPU spinning (yields to RTOS scheduler)
    vTaskDelay(1);
  }
}


// ------------------- Main initialization function ------------------- //
void setup() {
  // Save boot and reset reasons at the very beginning of setup
  bootWakeupCause = esp_sleep_get_wakeup_cause();
  bootResetReason = esp_reset_reason();
  bootTriggeredByButton = (bootWakeupCause == ESP_SLEEP_WAKEUP_EXT0 || bootWakeupCause == ESP_SLEEP_WAKEUP_EXT1 || (getWioButtonRawState() == LOW));

  // Init serial port (virtual over native USB)
  Serial.setTxBufferSize(1024);
  Serial.setRxBufferSize(128);
  Serial.begin(SERIAL_BAUD_RATE);

  // Init internal CPU temperature sensor
  temp_sensor_config_t temp_sensor_config = TSENS_CONFIG_DEFAULT();
  temp_sensor_config.dac_offset = TSENS_DAC_L2; // range: -10C to 80C
  if (temp_sensor_set_config(temp_sensor_config) == ESP_OK) {
    if (temp_sensor_start() == ESP_OK) {
      tempSensorOk = true;
    }
  }

  // Init random number generator
  randomSeed(esp_random());

  // Disable sleep-permanent pins
  gpio_hold_dis((gpio_num_t)AMP_SD_PIN); // D2 / GPIO 3 (Mute / Vsense)
  gpio_hold_dis(GPIO_NUM_8);             // D9 / GPIO 8 (LoRa MISO)
  rtc_gpio_deinit(GPIO_NUM_4);           // D3 / GPIO 4

  // Set amplifier to default muted state
  muteAmplifier();

  // Smart-detect if potentiometers are connected to D0, D1
  // detect_potentiometers();  // Disabled for deployed version

  initLedsAndButtons();
  updateLedsAndButtons(); // Perform initial sample

  // Init button states
  wioButton.debouncedState = getWioButtonRawState();
  wioButton.lastRawState = getWioButtonRawState();
  extButton.debouncedState = getExternalButtonRawState();
  extButton.lastRawState = getExternalButtonRawState();

  loraInitOk = TimeSyncLoRa::init(NODE_ID == NODE_A);

  // Mount LittleFS filesystem
  fileSystemOk = initFileStorage();

  // Setup I2S audio pipeline
  //audioLogger = &nullPrint;
  audioOut = new FilteredAudioOutputI2S();
  audioOut->SetVolumeGain(getTargetVolume_log());
  audioOut->SetPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  mp3 = new AudioGeneratorMP3();
  
  // Open file system, scan for mp3-files, put in library
  scanSoundFiles();

  // Initialize Master Audio Scheduler module
  Scheduler::init();

  // Populate initial readings to fill the ring buffers immediately
  initAdcReadings();

  // ---------------- CPU 0 ------------------ //
  // Start the background LoRa updates task on Core 0
  // Priority 5 = Medium
  xTaskCreatePinnedToCore(task_lora, "lora_task", 4096, NULL, 5, NULL, 0);

  // Start the custom main loop task on Core 0
  // Priority 2 = Low
  xTaskCreatePinnedToCore(task_main, "main_loop_task", 8192, NULL, 2, NULL, 0);

  // ---------------- CPU 1 ------------------ //
  // Start the unified 50 Hz background hardware processing task on Core 1
  // Priority 4 = Higher than audio task (Priority 3) to ensure low latency user input detection
  xTaskCreatePinnedToCore(task_buttons_leds, "button_LED_task", 4096, NULL, 4, NULL, 1);

  // Start the background audio decoding task on Core 1
  // Priority 3 = Higher than main_loop_task (Priority 2) to ensure smooth playback
  xTaskCreatePinnedToCore(task_audio, "audio_task", 4096, NULL, 3, NULL, 1);

  // Initialize the default playback mode state machine at boot
  PlaybackMode defaultMode = (PlaybackMode)currentPlaybackMode;
  currentPlaybackMode = (PlaybackMode)99; // force change logic to execute
  setPlaybackMode(defaultMode);

  // Trigger initialized sound on hardware boot/reset or button-triggered wakeup
  if (bootResetReason == ESP_RST_POWERON || bootResetReason == ESP_RST_EXT || bootTriggeredByButton) {
    setWioLedMode(LED_MODE_ON); // Turn green LED ON
    playInitSound = true;
  }

}



// ------------------- Sleep transition helpers ------------------- //
void goToSleep() {
  Serial.println("[Power] Transitioning to low-power IDLE (Light Sleep)...");
  
  muteAmplifier();
  setXiaoLedMode(LED_MODE_OFF);
  setWioLedMode(LED_MODE_OFF);
  
  TimeSyncLoRa::setSystemState(TimeSyncLoRa::SystemState::IDLE, true);
}


void enterLightSleepIfNeeded() {
#if (DEBUG_NO_SLEEP == 1)
  return;
#endif

  // Do not enter light sleep if scheduler is actively running on Master node
  if (NODE_ID == NODE_A && Scheduler::isRunning()) {
    return;
  }

  // Only enter light sleep if not in OTA mode, no active audio, and no play scheduled
  bool isAudioActive = (mp3 && mp3->isRunning()) || (wavGen && wavGen->isRunning());
  if (!otaModeActive && !isAudioActive ) {
    uint32_t msToNextSync = TimeSyncLoRa::getMsUntilNextSync();
    
    // Master Node wakes up 10 ms early to prepare radio/TCXO before the interval
    uint32_t sleepMs = msToNextSync;
    if (NODE_ID == NODE_A) {
      sleepMs = (sleepMs > 10) ? (sleepMs - 10) : 0;
    }
    
    if (sleepMs == 0) {
      return; // Sync is due now, do not sleep
    }
    
    Serial.flush();
    
    // Mute amplifier during sleep if it was unmuted
    bool wasUnmuted = !ampIsMuted;
    if (wasUnmuted) {
      muteAmplifier();
    }
    
    // Enable wakeup on LoRa DIO1 (GPIO 39) going HIGH
    gpio_wakeup_enable((gpio_num_t)LORA_DIO1, GPIO_INTR_HIGH_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    
    // Enable wakeup on Wio Button (GPIO 21) going LOW
    esp_sleep_enable_ext1_wakeup(1ULL << 21, ESP_EXT1_WAKEUP_ANY_LOW);
    
    // Sleep capped at 10 seconds for general loop housekeeping
    sleepMs = min(sleepMs, (uint32_t)10000);
    esp_sleep_enable_timer_wakeup(sleepMs * 1000ULL);
    
    esp_light_sleep_start();
  }
}

bool setCPUfreq(uint32_t freq) {
  // Sanity check on valid frequencies
  if (freq != CPU_FCK_HIGH && freq != CPU_FCK_MED && freq != CPU_FCK_LOW) {
    Serial.printf("[Power] Invalid CPU frequency: %d MHz.\n", freq);
    return false;
  }

  // Prevent scaling down CPU clock if audio is actively playing
  bool isAudioActive = (mp3 && mp3->isRunning()) || (wavGen && wavGen->isRunning());
  if (isAudioActive && freq < CPU_FCK_HIGH) {
    Serial.printf("[Power] Scale-down to %d MHz blocked: Audio is active.\n", freq);
    return false;
  }

  // Update WIO-LED according to CPU speed and state
  if (TimeSyncLoRa::systemState == TimeSyncLoRa::SystemState::IDLE) {
    setWioLedMode(LED_MODE_OFF);
  } else if (freq == CPU_FCK_HIGH) {
    setWioLedMode(LED_MODE_ON);
  } else {
    setWioLedMode(LED_MODE_BLINK_SUPERSLOW);
  }

  // Check if CPU freq needs to be changed
  if (getCpuFrequencyMhz() != freq) {
    setCpuFrequencyMhz(freq);
    Serial.printf("[Power] Setting CPU clock to %d MHz.\n", freq);
    return true;
  }
  return false;
}

// ------------------- Helper functions ------------------- //

uint32_t getMasterTime() {
  // Return the Master time
  // If not available, return the local time.
  return TimeSyncLoRa::getMasterTime();
}

uint8_t nodeID_check(uint8_t node_ID) {
  // Sanity check node_ID and clamp to valid range
  if (node_ID > 5) {
    node_ID = NODE_A;
  } else if (node_ID < 0) {
    node_ID = NODE_A;
  }
  return node_ID;
}

void pot2_to_dfs(uint8_t node_ID) {
  // Aplly pot2 to DFS to node_ID
  // Audio continuous frequency shift via Hilbert transform
  // Output range 0 - 2000 mHz
  const int16_t max_dfs = 2000; // 2.0 Hz 
  float p2 = getPot_scaled(2);
  int16_t dfs = (int16_t)roundf(p2 * max_dfs);
  dfs = constrain(dfs, 0, max_dfs);
  node_ID = nodeID_check(node_ID);
  targetNodeConfigs[node_ID].setDfsFreqMhz(dfs);
  activeDfsFreq_mHz = dfs;
}


void applyADCvalues() {
  // Use ADC values and apply them to whatever function needed.
  // Assuming all ADC-readings are already done by periodic task
  
  if (NODE_ID == NODE_A) {
    // Use pot2 to set DFS on master node
    // pot2_to_dfs(NODE_ID);  // DISABLED
  }
}


// ------------------ Misc serial and printout functions ------------------  //

void handleSerialCommands() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.length() == 0) return;

    if (cmd == "dlna") {
#if (ENABLE_DLNA == 1)
      toggleDlnaMode();
#else
      Serial.println("[Serial] Error: DLNA mode is disabled at compile time.");
#endif
    }
    else if (cmd.startsWith("mode")) {
      String param = cmd.substring(4);
      param.trim();
      int m = param.toInt();
#if (ENABLE_DLNA == 1)
      if (m >= 0 && m <= 2) {
        setPlaybackMode((PlaybackMode)m);
      } else {
        Serial.println("[Serial] Error: Playback Mode must be 0 (LOCAL), 1 (LORA), or 2 (DLNA)");
      }
#else
      if (m >= 0 && m <= 1) {
        setPlaybackMode((PlaybackMode)m);
      } else {
        Serial.println("[Serial] Error: Playback Mode must be 0 (LOCAL) or 1 (LORA). DLNA is disabled.");
      }
#endif
    }
    else if (cmd == "online" || cmd == "slaves") {
      TimeSyncLoRa::printSlaveStatusTable();
    }
    else if (cmd.startsWith("s ")) {
      int node_idx = 0;
      int online_val = 0;
      int vbat_val = 0;
      if (sscanf(cmd.c_str(), "s %d %d %d", &node_idx, &online_val, &vbat_val) == 3) {
        if (node_idx >= 1 && node_idx <= 4) {
          int idx = node_idx - 1;
          TimeSyncLoRa::slaveTrackers[idx].online = (online_val != 0);
          TimeSyncLoRa::slaveTrackers[idx].vBat = (uint8_t)constrain(vbat_val, 0, 255);
          if (online_val != 0) {
            TimeSyncLoRa::slaveTrackers[idx].lastSeenTimestamp = millis(); // Refresh last seen
          } else {
            TimeSyncLoRa::slaveTrackers[idx].lastSeenTimestamp = 0; // Clear last seen
          }
          Serial.printf("[Serial] Forced Slave %d status: Online=%d, vBat=%d (%0.1f V)\n", 
                        node_idx, online_val, vbat_val, vbat_val / 10.0f);
        } else {
          Serial.println("[Serial] Error: Node ID must be 1 to 4.");
        }
      } else {
        Serial.println("[Serial] Error: Invalid format. Use 's <slave_idx_1_to_4> <online_0_or_1> <vbat_scaled_V_10>'");
      }
    }
    else if (cmd == "catalog" || cmd == "ls") {
      scanSoundFiles();
      printStorageCatalog();
    }
    else if (cmd == "h" || cmd == "?" || cmd == "help") {
      printWelcomeMessage();
    }
    else if (cmd == "p") {
      Serial.println("\n[Serial] Simulating Master single-press button click...\n");
      onButtonSingleClick();
    }
    else if (cmd == "test_storage") {
      Serial.println("\n--- [STORAGE SELF-TEST START] ---");
      bool success = true;
      
      // Test 1: Check LittleFS initialization
      Serial.println("[Test 1] Checking LittleFS... ");
      if (hasFile("battery_high.mp3")) {
        Serial.println("  -> Pass: LittleFS flash file detected.");
      } else {
        Serial.println("  -> Fail: LittleFS flash file NOT detected.");
        success = false;
      }
      
      if (psramOk) {
        // Test 2: Write to PSRAM
        Serial.println("[Test 2] Writing dummy file to PSRAM... ");
        const char* dummyData = "This is a dummy MP3 data sequence for verification.";
        size_t dummySize = strlen(dummyData);
        if (writePsramFile("/dummy_test.mp3", (const uint8_t*)dummyData, dummySize)) {
          Serial.println("[FileStorage] Wrote '/dummy_test.mp3' (51 bytes) to PSRAM.");
          Serial.println("  -> Pass: Dummy file written to PSRAM.");
        } else {
          Serial.println("  -> Fail: Dummy file failed to write to PSRAM.");
          success = false;
        }
        
        // Test 3: Check in catalog
        Serial.println("[Test 3] Checking if file exists in catalog... ");
        if (hasFile("dummy_test.mp3")) {
          Serial.println("  -> Pass: File detected in storage registry.");
        } else {
          Serial.println("  -> Fail: File NOT detected in storage registry.");
          success = false;
        }
        
        // Test 4: Validate integrity
        Serial.println("[Test 4] Validating PSRAM data integrity... ");
        if (validatePsramIntegrity()) {
          Serial.println("  -> Pass: Checksums and bounds validated.");
        } else {
          Serial.println("  -> Fail: PSRAM integrity validation failed.");
          success = false;
        }
        
        // Test 5: Read back file content
        Serial.println("[Test 5] Opening and reading back file source... ");
        AudioFileSource* src = openAudioFile("dummy_test.mp3");
        if (src && src->isOpen()) {
          uint8_t readBuf[64] = {0};
          uint32_t bytesRead = src->read(readBuf, sizeof(readBuf) - 1);
          readBuf[bytesRead] = '\0';
          if (strcmp((const char*)readBuf, dummyData) == 0) {
            Serial.println("  -> Pass: Content read back matched exactly.");
          } else {
            Serial.printf("  -> Fail: Read back '%s', expected '%s'\n", (const char*)readBuf, dummyData);
            success = false;
          }
          delete src;
        } else {
          Serial.println("  -> Fail: Failed to open PSRAM source file.");
          if (src) delete src;
          success = false;
        }
        
        // Test 6: Delete file from PSRAM
        Serial.println("[Test 6] Deleting file from PSRAM... ");
        if (deletePsramFile("dummy_test.mp3")) {
          Serial.println("  -> Pass: File deleted and registry updated.");
        } else {
          Serial.println("  -> Fail: Failed to delete file from PSRAM.");
          success = false;
        }
      } else {
        Serial.println("[Test 2] Writing dummy file to PSRAM... -> Skipped (PSRAM Disabled)");
        Serial.println("[Test 3] Checking if file exists in catalog... -> Skipped (PSRAM Disabled)");
        Serial.println("[Test 4] Validating PSRAM data integrity... -> Skipped (PSRAM Disabled)");
        Serial.println("[Test 5] Opening and reading back file source... -> Skipped (PSRAM Disabled)");
        Serial.println("[Test 6] Deleting file from PSRAM... -> Skipped (PSRAM Disabled)");
      }
      
      Serial.println("=========================================");
      if (success) {
        Serial.println("RESULT: TEST_STORAGE_PASS");
      } else {
        Serial.println("RESULT: TEST_STORAGE_FAIL");
      }
    }
    else if (cmd.startsWith("v")) {
      int pct = cmd.substring(1).toInt();
      pct = constrain(pct, 0, 100);
      
      setTargetVolume_pct(pct);
      
      if (audioOut) {
        audioOut->SetVolumeGain(getTargetVolume_log());
      }
      Serial.printf("\n[Serial] Volume updated to: %d%% (Gain: %.3f)\n\n", pct, getTargetVolume_log());
      
      if (NODE_ID == NODE_A) {
        TimeSyncLoRa::broadcastSyncBeacon();
      }
    } 
    else if (cmd.startsWith("d")) {
      int ms = cmd.substring(1).toInt();
      if (ms >= 0 && ms <= 1000) {
        targetPlaybackDelay_ms = ms;
        Serial.printf("\n[Serial] Broadcast Playback Delay updated to: %d ms\n\n", targetPlaybackDelay_ms);
      } else {
        Serial.println("[Serial] Error: Delay must be between 0 and 1000 ms");
      }
    } 
    else if (cmd.startsWith("m")) {
      int mode = cmd.substring(1).toInt();
      if (mode >= 0 && mode <= 4) {
        currentDspMode = mode;
        Serial.printf("\n[Serial] DSP Mode updated to: %d\n\n", currentDspMode);
        if (NODE_ID == NODE_A) {
          TimeSyncLoRa::broadcastSyncBeacon();
        }
      } else {
        Serial.println("[Serial] Error: DSP Mode must be 0 to 4");
      }
    }
    else if (cmd.startsWith("c ")) {
      int node_idx = 0;
      int dqs = 0;
      int dfs = 0;
      if (sscanf(cmd.c_str(), "c %d %d %d", &node_idx, &dqs, &dfs) == 3) {
        if (node_idx >= 0 && node_idx < 5) {
          targetNodeConfigs[node_idx].setDqsDegrees((int16_t)dqs);
          targetNodeConfigs[node_idx].setDfsFreqMhz((int16_t)dfs);
          Serial.printf("\n[Serial] Node %d configuration updated: DQS=%d deg, DFS=%d mHz\n\n", 
                        node_idx, dqs, dfs);
          // If we updated the local node configuration, apply it immediately
          if (node_idx == NODE_ID) {
            activeDqsDegrees = (int16_t)dqs;
            activeDfsFreq_mHz = (int16_t)dfs;
            Serial.printf("[Serial] Master local spatial config applied: DQS=%d deg, DFS=%d mHz\n\n", 
                          activeDqsDegrees, activeDfsFreq_mHz);
          }
        } else {
          Serial.println("\n[Serial] Error: Node ID must be 0 to 4 (A to E)\n");
        }
      } else {
        Serial.println("\n[Serial] Error: Invalid format. Use 'c <node_id> <dqs_degrees> <dfs_freq_mHz>'\n");
      }
    }
    else if (cmd.startsWith("play ")) {
      String filename = cmd.substring(5);
      filename.trim();
      Serial.printf("[Serial] Starting playback of: %s\n", filename.c_str());
      playSound(filename);
    }
    else if (cmd == "a") {
      Serial.println("\n[Audio Debug] Starting playback of radio_ok variety and polling variables...");
      playRandomAudioFile( SYSTEM_SOUND_LORA_OK );
      unsigned long start = millis();
      while (millis() - start < 4000) {
        bool isAudioActive = (mp3 && mp3->isRunning()) || (wavGen && wavGen->isRunning());
        Serial.printf("  Time: %lu ms | mp3 pointer: %p | isRunning: %s | isAudioActive: %s | Freq: %d MHz\n", 
                      millis() - start, 
                      mp3, 
                      (mp3 && mp3->isRunning()) ? "TRUE" : "FALSE", 
                      isAudioActive ? "TRUE" : "FALSE",
                      (int)getCpuFrequencyMhz());
        vTaskDelay(pdMS_TO_TICKS(100));
      }
      Serial.println("[Audio Debug] Finished polling.\n");
    }
    else if (cmd == "f") {
      Serial.printf("\n[Clock Test] Current CPU frequency: %d MHz\n", getCpuFrequencyMhz());
      uint32_t freqs[] = {240, 160, 120, 80, 40, 20};
      for (uint32_t f : freqs) {
        bool ok = setCpuFrequencyMhz(f);
        Serial.printf("  Try set to %u MHz -> Result: %s | Active Freq: %u MHz\n", 
                      f, ok ? "OK" : "FAIL", getCpuFrequencyMhz());
      }
      setCpuFrequencyMhz(CPU_FCK_MED);
      Serial.printf("[Clock Test] Reverted to standby frequency: %d MHz\n\n", getCpuFrequencyMhz());
    }
    else if (cmd.startsWith("t ")) {
      // Format: t <target_node_id_hex> [filename]
      char target_hex[8] = {0};
      char filename[64] = {0};
      int parsed = sscanf(cmd.c_str(), "t %7s %63s", target_hex, filename);
      if (parsed >= 1) {
        uint8_t target_id = (uint8_t)strtol(target_hex, NULL, 16);
        String fn = String(filename);
        fn.trim();
        if (fn.length() == 0) {
          fn = getRandomNonSystemFile();
          if (fn.length() == 0) {
            fn = "/lora_sync_ok.mp3";
          }
        }
        if (fn == "none" || fn == "/none" || fn == "NULL" || fn == "/NULL") {
          fn = "";
        } else if (!fn.startsWith("/")) {
          fn = "/" + fn;
        }
        
        Serial.printf("[Serial] Triggering playback of %s to Target Node 0x%02X\n", fn.c_str(), target_id);
        TimeSyncLoRa::broadcastPlayTrigger(fn.c_str(), targetPlaybackDelay_ms, targetNodeConfigs, target_id);
      } else {
        Serial.println("[Serial] Error: Invalid format. Use 't <target_node_id_hex> [filename]'");
      }
    }
    else if (cmd.startsWith("sched")) {
      String sub = cmd.substring(5);
      sub.trim();
      if (sub.length() == 0 || sub == "status") {
        Scheduler::printStatus();
      } else if (sub.startsWith("preset ") || sub.startsWith("start ")) {
        String p = sub.substring(sub.indexOf(' ') + 1);
        p.trim();
        Scheduler::startPreset(p);
      } else if (sub == "stop" || sub == "off") {
        Scheduler::stopAllSchedules();
      } else if (sub.startsWith("set ")) {
        // Syntax: sched set <folder> <min_sec> <max_sec> <min_vol> <max_vol>
        char folder[32] = {0};
        uint32_t minSec = 5, maxSec = 20;
        int minVol = 30, maxVol = 80;
        if (sscanf(sub.c_str(), "set %31s %u %u %d %d", folder, &minSec, &maxSec, &minVol, &maxVol) >= 1) {
          Scheduler::ScheduleConfig config;
          strncpy(config.name, folder, sizeof(config.name) - 1);
          strncpy(config.folder, folder, sizeof(config.folder) - 1);
          config.enabled = true;
          config.periodMinSec = minSec;
          config.periodMaxSec = maxSec;
          config.volumeMinPct = (uint8_t)constrain(minVol, 0, 100);
          config.volumeMaxPct = (uint8_t)constrain(maxVol, 0, 100);
          config.targetMode = Scheduler::TARGET_RANDOM_NODE;
          config.specificNodeId = 0;
          Scheduler::setSchedule(config);
        } else {
          Serial.println("[Serial] Usage: sched set <folder> <min_sec> <max_sec> <min_vol> <max_vol>");
        }
      } else {
        Scheduler::startPreset(sub);
      }
    }
  }
}


void checkSerialConnectionState() {
  static bool lastSerialConnected = false;
  bool currentSerialConnected = (bool)Serial;
  if (currentSerialConnected && !lastSerialConnected) {
    printResetStatus();
    printWelcomeMessage();
  }
  lastSerialConnected = currentSerialConnected;
}


void printStatusSerial() {
  // Print out regular status on serial. Run this at max 4 Hz to prevent serial overflow.
  
  float cpuTemperature = readCPUTemperature();
  float batVoltage = getVbat();
  bool loraStatus = (TimeSyncLoRa::radioMode != 0) && TimeSyncLoRa::checkHardwareConnection();

  uint32_t tsyncMs = TimeSyncLoRa::getTimeSinceLastSyncMs();

  // 1. Header with Node letter
  Serial.printf("[Node %c] | ", 
                'A' + NODE_ID
                );
  
  // 2. Up-time & status
  char syncStr[16] = {0};
  if (NODE_ID == NODE_A) {
    // Master Node: Print master time and letters of all online nodes
    int idx = 0;
    for (int i = 0; i < 4; i++) {
      if (TimeSyncLoRa::slaveTrackers[i].online) {
        syncStr[idx++] = 'B' + i;
      } else {
        syncStr[idx++] = ' ';
      }
    }
    syncStr[idx] = '\0';
    
    Serial.printf("%7.0f | [%4s] | ",
                (float)millis() / 1000.0f,
                syncStr
                );
  } else {
    // Slave nodes: Print slave time, master time, and sync time in seconds
    if (tsyncMs == 999999) {
      strcpy(syncStr, "  never");
    } else {
      sprintf(syncStr, "%7.0f", (float)tsyncMs / 1000.0f);
    }
    Serial.printf("%7.0f %7.0f %7s | ",
                (float)millis() / 1000.0f,
                (float)getMasterTime() / 1000.0f,
                syncStr
                );
  }

  Serial.printf("LoRa: %s %d %s | ", 
                TimeSyncLoRa::radioMode == 0 ? "OFF" : " ON",
                (int)TimeSyncLoRa::radioMode,
                TimeSyncLoRa::systemStateToString(TimeSyncLoRa::systemState)
                );

  // 4. Audio status (DSP Mode, Volume, Mute state)
  Serial.printf("Audio: %d %2d%% %s %3d° %4d mHz | ",
                currentDspMode,
                getTargetVolume_pct(),
                !ampIsMuted ? " ON" : "OFF",
                activeDqsDegrees,
                activeDfsFreq_mHz
                );

  // 5. Battery voltage and CPU temperature
  Serial.printf("Bat: %.1f V | CPU: %.0f°C @ %d MHz | ",
                batVoltage,
                cpuTemperature,
                (int)getCpuFrequencyMhz()
                );

  #if 0  // Disable button and pot printouts for production version
    // 6. Button status
    Serial.printf("Btns: %d %d | ", 
                  wioButton.debouncedState,
                  extButton.debouncedState
                  );

    // 7. Potentiometer (printed as uint8_t, after digital filtering)
    char p2Str[8];
    if (pot2Connected) {
        sprintf(p2Str, "%3u", getPot_uint8(2));
    } else {
        strcpy(p2Str, "N/A");
    }
    Serial.printf("Pots: %3s | ",
                  p2Str
                  );
  #endif

  extern AudioState audioState;
  if (audioOut) {
      Serial.printf("DSP Margin: %.1f ± %.1f%% | ",
                    audioOut->get_DSP_margin_avg(),
                    audioOut->get_DSP_margin_std()
                    );
  } else {
      Serial.printf("DSP Margin: N/A | ");
  }
  Serial.printf("File: %s | ", currentPlayingFile.length() > 0 ? currentPlayingFile.c_str() : "None");
  
  // End long string with newline
  Serial.printf("\n");
}


void printPinStatus() {
  Serial.println("Pin States right before sleep (1=HIGH, 0=LOW):");
  Serial.print("  D0  (GPIO  1 ):   "); Serial.println(digitalRead(D0));
  Serial.print("  D1  (GPIO  2 ):   "); Serial.println(digitalRead(D1));
  Serial.print("  D2  (GPIO  3 ):   "); Serial.println(digitalRead(D2));
  Serial.print("  D3  (GPIO  4 ):   "); Serial.println(digitalRead(D3));
  Serial.print("  D4  (GPIO  5 ):   "); Serial.println(digitalRead(D4));
  Serial.print("  D5  (GPIO  6 ):   "); Serial.println(digitalRead(D5));
  Serial.print("  D6  (GPIO 43 ):  "); Serial.println(digitalRead(D6));
  Serial.print("  D7  (GPIO 44 ):  "); Serial.println(digitalRead(D7));
  Serial.print("  D8  (GPIO  7 ):   "); Serial.println(digitalRead(D8));
  Serial.print("  D9  (GPIO  8 ):   "); Serial.println(digitalRead(D9));
  Serial.print("  D10 (GPIO  9 ):  "); Serial.println(digitalRead(D10));
}


void printWelcomeMessage() {
  Serial.println("\n=========================================");
  Serial.printf("forestChirp Node %c - Diagnostic Dashboard\n", 'A' + NODE_ID);
  Serial.println("=========================================");
  Serial.printf("DSP Mode:             %d\n", currentDspMode);
  Serial.printf("Volume (Log / Pct):   %.2f (%d%%)\n", getTargetVolume_log(), getTargetVolume_pct());
  Serial.printf("Amplifier Muted:      %s\n", ampIsMuted ? "Yes" : "No");
  Serial.printf("Battery Voltage:      %.2f V\n", getVbat());
  Serial.printf("CPU Temperature:      %.1f C\n", readCPUTemperature());
  Serial.printf("Pots Connected:       Pot2: %s (R1=%d, R2=%d)\n",
                pot2Connected ? "YES" : "NO", pot2_v1, pot2_v2);
  Serial.printf("Temp Sensor Status:   %s\n", tempSensorOk ? "ENABLED" : "FAILED");
  Serial.printf("Filesystem Mount:     %s\n", fileSystemOk ? "MOUNTED" : "FAILED");
  Serial.printf("SD-Card Status:       %s\n", ENABLE_SD_CARD ? (sdOk ? "MOUNTED" : "FAILED (REVERTED TO FLASH)") : "DISABLED");
  Serial.printf("LoRa TimeSync Init:   %s\n", loraInitOk ? "SUCCESS" : "FAILED");
  Serial.printf("LoRa Radio Mode:      %d (%s)\n", TimeSyncLoRa::radioMode, TimeSyncLoRa::radioMode == 0 ? "OFF" : "ON");
  Serial.printf("System State:         %s\n", TimeSyncLoRa::systemStateToString(TimeSyncLoRa::systemState));
  Serial.printf("Sync Age:             %.2f s\n", (float)TimeSyncLoRa::getTimeSinceLastSyncMs() / 1000.0f);
  Serial.printf("Total Sound Files:    %d\n", (int)mp3Files.size());
  Serial.println("=========================================\n");
}


void printResetStatus() {
  Serial.println("\n--- [DIAGNOSTIC BOOT REPORT] ---");
  Serial.print("Wakeup Cause: ");
  switch (bootWakeupCause) {
    case ESP_SLEEP_WAKEUP_UNDEFINED: Serial.println("UNDEFINED (Power-on Reset / Crash)"); break;
    case ESP_SLEEP_WAKEUP_ALL: Serial.println("ALL"); break;
    case ESP_SLEEP_WAKEUP_EXT0: Serial.println("EXT0"); break;
    case ESP_SLEEP_WAKEUP_EXT1: Serial.println("EXT1 (Button Wakeup)"); break;
    case ESP_SLEEP_WAKEUP_TIMER: Serial.println("TIMER (60s Sleep)"); break;
    case ESP_SLEEP_WAKEUP_TOUCHPAD: Serial.println("TOUCHPAD"); break;
    case ESP_SLEEP_WAKEUP_ULP: Serial.println("ULP"); break;
    case ESP_SLEEP_WAKEUP_GPIO: Serial.println("GPIO"); break;
    case ESP_SLEEP_WAKEUP_UART: Serial.println("UART"); break;
    default: Serial.println(bootWakeupCause); break;
  }
  
  Serial.print("Reset Reason: ");
  switch (bootResetReason) {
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
    default:                Serial.println(bootResetReason); break;
  }
  Serial.printf("SD-Card Init Status:  %s\n", ENABLE_SD_CARD ? (sdOk ? "MOUNTED" : "FAILED (REVERTED TO FLASH)") : "DISABLED");
  
  if (bootTriggeredByButton) {
    Serial.println("[Button] Boot/Wakeup triggered by Button.");
  } else {
    Serial.println("[System] Timer wakeup. Triggering playback...");
  }
  
  printPinStatus();
  Serial.flush(); // Block execution until Serial transmit buffer is emptied 
}

