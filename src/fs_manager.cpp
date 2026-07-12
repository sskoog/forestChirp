#include "fs_manager.h"
#include "config.h"
#include "audio_output.h"
#include <LittleFS.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>

#include "leds_buttons.h"
#include "adc.h"

// External pipeline pointers defined in main.cpp
extern AudioGeneratorMP3 *mp3;
extern FilteredAudioOutputI2S *out;
extern uint32_t playStartTime;
extern unsigned long lastPlaybackTime;

AudioFileSourceLittleFS *fileSource = nullptr;
AudioFileSourceBuffer *buff = nullptr;

std::vector<String> mp3Files;
String currentPlayingFile = "";

volatile PlaybackState currentPlaybackState = PLAYSTATE_IDLE;
unsigned long stateTransitionTime = 0;

void initFileSystem() {
  Serial.print("[LittleFS] Mounting... ");
  if (!LittleFS.begin(false)) {
    Serial.println("failed! Format and retry...");
    LittleFS.begin(true);
  } else {
    Serial.println("mounted.");
  }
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
      if (name.endsWith(".mp3")) {
        // Strip leading slash if present (LittleFS paths sometimes differ)
        if (name.startsWith("/")) {
          name = name.substring(1);
        }
        
        // Exclude system sounds from random selection catalog
        if (name == "initialized.mp3" ||
            name == "battery_high.mp3" ||
            name == "battery_medium.mp3" ||
            name == "battery_low.mp3" ||
            name == "lora_sync_ok.mp3" ||
            name == "radio_failed.mp3") {
          Serial.print("  [System File] ");
          Serial.print(name);
          Serial.print(" - ");
          Serial.print( file.size()/1024 );
          Serial.println(" kb");
        } else {
          mp3Files.push_back(name);
          Serial.print("  [File] ");
          Serial.print(name);
          Serial.print(" - ");
          Serial.print( file.size()/1024 );
          Serial.println(" kb");
        }
      }
    }
    file = root.openNextFile();
  }
  Serial.print("[Catalog] Scan complete. Total files found: ");
  Serial.println(mp3Files.size());
}

void playSound(const String& targetFile, uint8_t volume) {
  Serial.print("[Playback] Starting: /");
  Serial.println(targetFile);
  currentPlayingFile = targetFile;
  
  if (currentPlaybackState != PLAYSTATE_IDLE) {
    muteAmplifier();
    if (mp3 && mp3->isRunning()) {
      mp3->stop();
    }
    currentPlaybackState = PLAYSTATE_IDLE;
  }
  
  cleanupAudioSources();
  
  String absolutePath = targetFile.startsWith("/") ? targetFile : "/" + targetFile;
  fileSource = new AudioFileSourceLittleFS(absolutePath.c_str());
  if (fileSource->isOpen()) {
    Serial.println("[Playback] File opened successfully.");
  } else {
    Serial.println("[Playback] Error: File failed to open!");
    currentPlayingFile = "";
    return;
  }
  
  // Decouple flash reads from high-frequency I2S interrupts using 4KB buffer
  buff = new AudioFileSourceBuffer(fileSource, 4096);
  
  // 1. Start the MP3 decoder (DAC starts outputting clocks)
  if (mp3->begin(buff, out)) {
    Serial.println("[Playback] MP3 decoder started.");
  } else {
    Serial.println("[Playback] Error: Failed to start MP3 decoder!");
    cleanupAudioSources();
    currentPlayingFile = "";
    return;
  }
  
  // 2. Immediately unmute the amplifier (no pre-grace delay)
  unmuteAmplifier();
  
  stateTransitionTime = millis();
  playStartTime = millis();
  currentPlaybackState = PLAYSTATE_DECODING;
}

void playRandomSound() {
  if (mp3Files.empty()) {
    Serial.println("[Playback] No MP3 files in memory!");
    return;
  }
  int idx = random(0, mp3Files.size());
  playSound(mp3Files[idx]);
}

void cleanupAudioSources() {
  if (buff) {
    delete buff;
    buff = nullptr;
  }
  if (fileSource) {
    delete fileSource;
    fileSource = nullptr;
  }
}

void handleAudioState() {
  // Main function for managing the audio state machine.
  
  unsigned long now = millis();
  
  switch (currentPlaybackState) {
    case PLAYSTATE_DECODING:
      // Normal decoding of mp3 and streaming of I2S samples.
      if (mp3 && mp3->isRunning()) {
        if ( !mp3->loop() ) {
          // End of MP3 reached, stream post-silence and mute.
          Serial.printf("[Playback] Decoder finished. Appending %d ms silence...\n", AUDIO_POST_GRACETIME_MS);
          if (out) {
            // Write silence only if output stream still exists. 
            // This prevents writing to memory not assigned for playback (crash)
            out->WriteSilence(AUDIO_POST_GRACETIME_MS);
          }
          stateTransitionTime = now;
          currentPlaybackState = PLAYSTATE_AMP_MUTE;
        }
        yield(); // Yield to RTOS to prevent USB CDC serial task starvation
      } else {
        // The decoder was stopped from outside this state machine. Reset state.
        currentPlaybackState = PLAYSTATE_AMP_MUTE;
        currentPlayingFile = "";
      }
      break;
      
    case PLAYSTATE_AMP_MUTE:
      // Transition gracefully from end of mp3-file to muted state, preventing pops and clicks.
      if (now - stateTransitionTime >= AUDIO_POST_GRACETIME_MS) {
        muteAmplifier();
        mp3->stop();
        setWioLedMode(LED_MODE_OFF);
        Serial.printf("[Playback] Finished playing. Duration: %lu ms\n", 
                      millis() - playStartTime);
                      
        bool wasInitSound = currentPlayingFile.endsWith("initialized.mp3");
        currentPlayingFile = ""; // Clear active file
        currentPlaybackState = PLAYSTATE_IDLE;
        lastPlaybackTime = millis();
        
        if ( wasInitSound ) {
          float voltage = getVbat();
          const char* level = getBatteryChargeLevel();
          String batFile = "/battery_medium.mp3";
          if (strcmp(level, "HIGH") == 0) {
            batFile = "/battery_high.mp3";
          } else if (strcmp(level, "LOW") == 0) {
            batFile = "/battery_low.mp3";
          }
          Serial.printf("[System] Battery voltage after init: %.3f V (%s). Playing: %s\n", voltage, level, batFile.c_str());
          playSound(batFile);
          playStartTime = millis();
        }
      }
      break;
      
    case PLAYSTATE_IDLE:
    default:
      break;
  }
}
