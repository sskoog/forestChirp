#include "audio_utils.h"
#include "config.h"
#include "leds_buttons.h"
#include <AudioFileSource.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioFileSourceBuffer.h>
#include "fs_manager.h"
#include "adc.h"

// External variables
extern unsigned long lastPlaybackTime;

// Audio sources
AudioFileSourceLittleFS *fileSource = nullptr;
AudioFileSourceBuffer *buff = nullptr;

String currentPlayingFile = "";
volatile PlaybackState currentPlaybackState = PLAYSTATE_IDLE;
unsigned long stateTransitionTime = 0;

// Audio decoder & output pointers
AudioGeneratorMP3 *mp3 = nullptr;
FilteredAudioOutputI2S *out = nullptr;

// Test Tone components
AudioGeneratorWAV *wavGen = nullptr;
class EndlessSineSource;
EndlessSineSource *sineSource = nullptr;
uint32_t playStartTime = 0;

// Sine wave generator parameters
volatile float toneFrequency = 444.0f;
volatile float targetVolume = VOLUME_DEFAULT;

volatile int targetPlaybackDelayMs = 0;  // (ms) delay from LORA-trigger received to audio playback 
volatile bool ampIsMuted = true;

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
                    
                    float phaseStep = (2.0f * PI * toneFrequency) / 44100.0f;
                    phase += phaseStep;
                    if (phase >= 2.0f * PI) {
                        phase -= 2.0f * PI;
                    }
                    
                    float raw_sine = sinf(phase) * 32767.0f * 0.2f;
                    *sampleOut = (int16_t)constrain(roundf(raw_sine), -32768, 32767);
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

void stopAudioStreams() {
    if (mp3 && mp3->isRunning()) {
        mp3->stop();
    }
    if (wavGen && wavGen->isRunning()) {
        wavGen->stop();
    }
}

void playTestTone() {
    stopAudioStreams();
    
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

void updateTestTone() {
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
}


void handleAudioState() {
  // Main function for managing the audio state machine.
  
  unsigned long now = millis();
  
  switch (currentPlaybackState) {
    case PLAYSTATE_DECODING:
      // Normal decoding of mp3 and streaming of I2S samples.
      if (mp3 && mp3->isRunning()) {
        if ( !mp3->loop() ) {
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


void printSoundFiles() {
  // Print all file names in the current mp3 library
  Serial.printf("[Catalog] Total files found: %d\n", mp3Files.size());
  for (int i = 0; i < mp3Files.size(); i++) {
    Serial.printf("  [%d]: %s\n", i+1, mp3Files[i].c_str());
  }
}

void playSound(const String& targetFile, uint8_t volume) {
  Serial.print("[Playback] Starting: /");
  Serial.println(targetFile);
  currentPlayingFile = targetFile;
  
  if (currentPlaybackState != PLAYSTATE_IDLE) {
    muteAmplifier();
    stopAudioStreams();
    currentPlaybackState = PLAYSTATE_IDLE;
  }
  
  cleanupAudioSources();
  
  String absolutePath = targetFile.startsWith("/") ? targetFile : "/" + targetFile;
  fileSource = new AudioFileSourceLittleFS(absolutePath.c_str());
  if (!fileSource->isOpen()) {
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


void scanSoundFiles() {
  // Scan through all files in file system, and print out the filenames for all mp3-files.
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
              // Nothing, skip these files. 
        } else {
          // Add file to mp3 library
          mp3Files.push_back(name);
        }
      }
    }
    file = root.openNextFile();
  }
  Serial.print("[Catalog] Scan complete. Total files found: ");
  Serial.println(mp3Files.size());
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
