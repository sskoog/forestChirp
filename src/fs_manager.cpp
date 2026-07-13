#include "fs_manager.h"
#include "config.h"
#include "audio_output.h"
#include <LittleFS.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>

#include "leds_buttons.h"
#include "adc.h"
#include "audio_utils.h"

// External pipeline pointers defined in audio_utils.cpp
extern unsigned long lastPlaybackTime;

std::vector<String> mp3Files;

bool initFileSystem() {
  if (!LittleFS.begin(false)) {
    return LittleFS.begin(true);
  }
  return true;
}


void printSoundFiles() {
  // Scan through all files in file system, and print out the filenames for all mp3-files.
  mp3Files.clear();
  File root = LittleFS.open("/");
  if (!root) {
    Serial.println("[LittleFS] Failed to open root directory!");
    return;
  }
  
  File file = root.openNextFile();
  int counter = 1;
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
          Serial.println(" kB");
        } else {
          mp3Files.push_back(name);
          Serial.printf("  [audio #%d]: ", counter);
          Serial.print(name);
          Serial.print(" - ");
          Serial.print( file.size()/1024 );
          Serial.println(" kB");
          counter++;
        }
      }
    }
    file = root.openNextFile();
  }
  Serial.print("[Catalog] Scan complete. Total files found: ");
  Serial.println(mp3Files.size());
}
