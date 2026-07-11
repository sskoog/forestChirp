#include "fs_manager.h"
#include "config.h"
#include "audio_output.h"
#include <LittleFS.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>

// External pipeline pointers defined in main.cpp
extern AudioGeneratorMP3 *mp3;
extern FilteredAudioOutputI2S *out;

AudioFileSourceLittleFS *fileSource = nullptr;
AudioFileSourceBuffer *buff = nullptr;

std::vector<String> mp3Files;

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
        mp3Files.push_back(name);
        Serial.print("  [File] ");
        Serial.print(name);
        Serial.print(" - ");
        Serial.print( file.size()/1024 );
        Serial.println(" kb");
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
  
  if (mp3 && mp3->isRunning()) {
    muteAmplifier();
    mp3->stop();
  }
  
  cleanupAudioSources();
  
  String absolutePath = targetFile.startsWith("/") ? targetFile : "/" + targetFile;
  fileSource = new AudioFileSourceLittleFS(absolutePath.c_str());
  if (fileSource->isOpen()) {
    Serial.println("[Playback] File opened successfully.");
  } else {
    Serial.println("[Playback] Error: File failed to open!");
    return;
  }
  
  // Decouple flash reads from high-frequency I2S interrupts using 4KB buffer
  buff = new AudioFileSourceBuffer(fileSource, 4096);
  
  // 1. Initialize the MP3 decoder first while the amplifier is still MUTED.
  // This parses the file headers and configures the I2S sample rate clocks silently.
  if (mp3->begin(buff, out)) {
    Serial.println("[Playback] MP3 decoder started.");
  } else {
    Serial.println("[Playback] Error: Failed to start MP3 decoder!");
    return;
  }
  
  // 2. Stream silence at the stable, newly configured sample rate
  if (out) {
    Serial.printf("[Playback] Streaming %dms silence for DAC & AMP stabilization...\n", AUDIO_PRE_GRACETIME_MS);
    // Max 50 ms can be witten to DMA buffers? Writing more will block until buffers are ready!?
    out->WriteSilence(AUDIO_PRE_GRACETIME_MS / 2); 
    delay(AUDIO_PRE_GRACETIME_MS / 2);
    unmuteAmplifier();
    out->WriteSilence(AUDIO_PRE_GRACETIME_MS / 2);
    delay(AUDIO_PRE_GRACETIME_MS / 2);
  }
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
