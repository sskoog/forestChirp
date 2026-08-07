#include "audio_utils.h"
#include "config.h"
#include "leds_buttons.h"
#include <AudioFileSource.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioFileSourceBuffer.h>
#include <AudioFileSourceHTTPStream.h>
#include "file_storage.h"
#include "adc.h"
#include "time_sync_lora.h"

// -------------- Global Audio Variables -------------- //
AudioState audioState = {
    "",              // currentPlayingFile
    "",              // previousPlayingFile
    AUDIO_IDLE,      // currentPlaybackState
    true,            // ampIsMuted
    444.0f,          // toneFrequency
    VOLUME_DEFAULT,  // targetVolume
    0,               // playStartTime
    0,               // playEndTime
    0,               // previousStartTime
    0                // previousEndTime
};

volatile int targetPlaybackDelay_ms = LORA_DEFAULT_PLAYBACK_DELAY_MS;
FilteredAudioOutputI2S *audioOut = nullptr;
AudioGeneratorMP3 *mp3 = nullptr;
AudioFileSource *fileSource = nullptr;
AudioFileSourceBuffer *audioFileBuffer = nullptr;
static uint8_t* audioBufferMem = nullptr;
AudioGeneratorWAV *wavGen = nullptr;
bool enablePlaybackDebug = true;

#include "freertos/semphr.h"

// Mutex for thread-safe request dispatch from other tasks to task_audio
SemaphoreHandle_t audioMutex = nullptr;

struct PlayRequest {
  bool pending = false;
  char filename[256] = {0};
  uint32_t startTime = 0;
  uint32_t duration_ms = 0;
};
PlayRequest playRequest;
volatile bool stopRequestPending = false;

// -------------- Helper Functions -------------- //
void playback_printf(const char* format, ...) {
    if (enablePlaybackDebug) {
        va_list args;
        va_start(args, format);
        char buf[256];
        vsnprintf(buf, sizeof(buf), format, args);
        va_end(args);
        Serial.print(buf);
    }
}

AudioFileSourceBuffer* createAudioBuffer(AudioFileSource* src, int size) {
    if (audioBufferMem) {
      free(audioBufferMem);
      audioBufferMem = nullptr;
    }
    audioBufferMem = (uint8_t*)malloc(size);
    if (audioBufferMem) {
      playback_printf("[Playback] Allocated %d bytes in SRAM for audio buffer\n", size);
      return new AudioFileSourceBuffer(src, audioBufferMem, size);
    } else {
      playback_printf("[Playback] WARNING: Failed to allocate memory for custom buffer, using default.\n");
      return new AudioFileSourceBuffer(src, size);
    }
}

class SineSource : public AudioFileSource {
public:
    // Constructor parameter durationSeconds determines length. If <=0.0, runs infinitely until it's terminated.
    // Constructor parameter sampleRate supports arbitrary standard frequencies (e.g. 11025, 22050, 32000, 44100 Hz)
    SineSource(float durationSeconds = 0.0f, uint32_t sampleRate = 44100) {
        pos = 0;
        this->durationSeconds = durationSeconds;
        uint32_t roundedRate = sampleRateChecker(sampleRate);
        if (roundedRate != sampleRate) {
            playback_printf("[Playback] Warning: Sample rate %u Hz rounded to nearest standard rate: %u Hz\n", sampleRate, roundedRate);
        }
        this->sampleRate = roundedRate;
        uint16_t channels = 1; // HARD-WIRED FOR MONO OUTPUT (1 channel)
        uint16_t bits_per_sample = 16; // 16-bit PCM samples
        uint32_t bytes_per_sec = roundedRate * channels * bits_per_sample / 8;
        
        if (durationSeconds <= 0.0f) {
            data_len = 0x7FFF0000; // Infinite length simulation
        } else {
            data_len = (uint32_t)(durationSeconds * (float)roundedRate) * 2; // Mono 16-bit = 2 bytes/sample
        }
        
        memcpy(wav_header.riff.chunk_id, "RIFF", 4);
        wav_header.riff.chunk_size = 4 + 8 + 16 + 8 + data_len;
        memcpy(wav_header.riff.format, "WAVE", 4);
        
        memcpy(wav_header.format.chunk_id, "fmt ", 4);
        wav_header.format.chunk_size = 16;
        wav_header.format.format_tag = 1; // PCM
        wav_header.format.channels = channels;
        wav_header.format.sample_per_sec = roundedRate;
        wav_header.format.avg_bytes_per_sec = bytes_per_sec;
        wav_header.format.block_align = channels * bits_per_sample / 8;
        wav_header.format.bits_per_sample = bits_per_sample;
        
        memcpy(wav_header.data.chunk_id, "data", 4);
        wav_header.data.chunk_size = data_len;
    }
    
    virtual ~SineSource() override {}
    
    virtual uint32_t read(void* data, uint32_t len) override {
        uint8_t* d = reinterpret_cast<uint8_t*>(data);
        uint32_t i = 0;
        uint32_t totalFileSize = 44 + data_len;
        
        if (pos >= totalFileSize) {
            return 0; // End Of File (EOF) reached
        }
        if (pos + len > totalFileSize) {
            len = totalFileSize - pos;
        }
        
        while (i < len) {
            uint32_t p = pos + i;
            if (p < 44) {
                d[i] = wav_header.bytes[p];
                i += 1;
            } else {
                if (i + 1 < len) {
                    int16_t* sampleOut = reinterpret_cast<int16_t*>(d + i);
                    
                    float phaseStep = (2.0f * PI * toneFrequency) / (float)sampleRate;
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
    virtual uint32_t getSize() override { return 44 + data_len; }
    virtual uint32_t getPos() override { return pos; }
    
private:
    float phase = 0.0f; // radians
    uint32_t pos = 0; // bytes
    uint32_t sampleRate = 44100; // Hz
    float durationSeconds = 0.0f; // seconds
    uint32_t data_len = 0x7FFF0000; // bytes
    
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

SineSource *sineSource = nullptr;

// -------------- Volume Management -------------- //
float getTargetVolume_log() {
    if (targetVolume < VOLUME_LOG_MIN) {
        return 0.0f;
    }
    float vol = constrain(targetVolume, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
#if (NODE_ID == NODE_E)
    vol *= 0.80f; // Permanent 20% lower volume attenuation offset for Node E (single 4 Ohm speaker driver)
#endif
    return vol;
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
    if (audioOut) {
        audioOut->SetVolumeGain(getTargetVolume_log());
    }
}

void setTargetVolume_pct(int pct) {
    pct = constrain(pct, 0, 100);
    if (pct == 0) {
        targetVolume = 0.0f;
    } else {
        float x = (float)(pct - 1) / 99.0f;
        float y_out = VOLUME_LOG_MIN * expf(x * logf(VOLUME_LOG_MAX / VOLUME_LOG_MIN));
        targetVolume = constrain(y_out, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
    }
    if (audioOut) {
        audioOut->SetVolumeGain(getTargetVolume_log());
    }
}

// -------------- Amplifier Control -------------- //
void muteAmplifier() {
    pinMode(AMP_SD_PIN, OUTPUT);
    digitalWrite(AMP_SD_PIN, LOW);
    ampIsMuted = true;
}

void unmuteAmplifier() {
    pinMode(AMP_SD_PIN, INPUT);
    ampIsMuted = false;
}

// -------------- Forward Declarations for Playback Machine -------------- //
void audio_idle_state();
void audio_ready_state();
void audio_streaming_state();

// -------------- Audio State Machine Functions -------------- //
bool AudioState::transitionToReady(const String& source, uint32_t startTime, uint32_t duration_ms) {
  // Set CPU frequency to high
  setCPUfreq(CPU_FCK_HIGH);

  // Always go through IDLE before READY
  if (currentPlaybackState != AUDIO_IDLE) {
    transitionToIdle();
  }
  
  currentPlayingFile = source;
  uint32_t now = getMasterTime();
  playStartTime = (startTime == 0) ? now : startTime;

  if (duration_ms > 0) {
    audioState.playEndTime = playStartTime + duration_ms;
  } else {
    audioState.playEndTime = 0;
  }
  
  playback_printf("[State] Transitioning from IDLE to READY for: %s\n", source.c_str());
  
  if (currentPlayingFile == "TONE") {
    if (!sineSource) {
      sineSource = new SineSource(0.0f, DEFAULT_SAMPLE_RATE);
    }
    if (!wavGen) {
      wavGen = new AudioGeneratorWAV();
    }
    audioOut->SetRate(DEFAULT_SAMPLE_RATE);

  } else if (currentPlayingFile.startsWith("http")) {
    fileSource = new AudioFileSourceHTTPStream(source.c_str());
    if (!fileSource || !fileSource->isOpen()) {
      playback_printf("[AudioState] ERROR: Failed to open HTTP stream!\n");
      if (fileSource) {
        delete fileSource;
        fileSource = nullptr;
      }
      transitionToIdle();
      return false;
    }
    bool isWav = false;
    if (currentPlayingFile.indexOf("ffmpegpcmdecode") != -1 || 
        currentPlayingFile.indexOf(".wav") != -1 || 
        currentPlayingFile.indexOf("wav") != -1 || 
        currentPlayingFile.indexOf("pcm") != -1) {
      isWav = true;
    }
    
    int bufferSize = isWav ? 65536 : 32768;
    audioFileBuffer = createAudioBuffer(fileSource, bufferSize);
    if (!audioFileBuffer) {
      playback_printf("[AudioState] Error: Failed to create audio buffer for HTTP stream\n");
      delete fileSource;
      fileSource = nullptr;
      transitionToIdle();
      return false;
    }
    audioOut->SetRate(DEFAULT_SAMPLE_RATE);
    
    if (isWav) {
      playback_printf("[AudioState] Initializing WAV/LPCM decoder for HTTP stream...\n");
      if (!wavGen) {
        wavGen = new AudioGeneratorWAV();
      }
      bool wav_init_ok = wavGen->begin(audioFileBuffer, audioOut);
      if (!wav_init_ok) {
        playback_printf("[AudioState] Error: Failed to initialize WAV decoder for HTTP stream\n");
        delete audioFileBuffer;
        audioFileBuffer = nullptr;
        delete fileSource;
        fileSource = nullptr;
        transitionToIdle();
        return false;
      }
    } else {
      playback_printf("[AudioState] Initializing MP3 decoder for HTTP stream...\n");
      bool mp3_init_ok = mp3->begin(audioFileBuffer, audioOut);
      if (!mp3_init_ok) {
        playback_printf("[AudioState] Error: Failed to initialize mp3 decoder for HTTP stream\n");
        delete audioFileBuffer;
        audioFileBuffer = nullptr;
        delete fileSource;
        fileSource = nullptr;
        transitionToIdle();
        return false;
      }
    }
  } else {
    fileSource = openAudioFile(source);
    if (!fileSource || !fileSource->isOpen()) {
      playback_printf("[AudioState] Error: Failed to open file %s!\n", source.c_str());
      if (fileSource) {
        delete fileSource;
        fileSource = nullptr;
      }
      transitionToIdle();
      return false;
    }
    audioFileBuffer = createAudioBuffer(fileSource, 2048);
    if (!audioFileBuffer) {
      playback_printf("[AudioState] Error: Failed to create audio buffer\n");
      delete fileSource;
      fileSource = nullptr;
      transitionToIdle();
      return false;
    }
    bool mp3_init_ok = mp3->begin(audioFileBuffer, audioOut);
    if (!mp3_init_ok) {
      playback_printf("[AudioState] Error: Failed to initialize mp3 decoder\n");
      delete audioFileBuffer;
      audioFileBuffer = nullptr;
      delete fileSource;
      fileSource = nullptr;
      transitionToIdle();
      return false;
    }
  }
  audioOut->WriteSilence_ms(10);
  currentPlaybackState = AUDIO_READY;
  return true;
}

bool AudioState::transitionToStreaming() {
  playback_printf("[AudioState] Transitioning from READY to STREAMING\n");
  
  bool success = false;
  if (currentPlayingFile == "") {
    Serial.println("[AudioState] ERROR: currentPlayingFile is empty, cannot transition to streaming");
    success = false;
  } else if (currentPlayingFile == "TONE") {
    success = wavGen->begin(sineSource, (AudioOutput*)audioOut);
  } else if (currentPlayingFile == "URL") {
    // NOT IMPLEMENTED YET
  } else {
    // Clear the I2S buffer, should there be too much silence stored.
    audioOut->ClearDmaBuffer();
    
    bool isWav = false;
    if (currentPlayingFile.indexOf("ffmpegpcmdecode") != -1 || 
        currentPlayingFile.indexOf(".wav") != -1 || 
        currentPlayingFile.indexOf("wav") != -1 || 
        currentPlayingFile.indexOf("pcm") != -1) {
      isWav = true;
    }
    
    if (isWav) {
      success = wavGen && wavGen->isRunning();
    } else {
      success = mp3 && mp3->isRunning();
    }
  }
  
  if (success) {
    TimeSyncLoRa::setSystemState(TimeSyncLoRa::SystemState::PLAY);
    audioState.previousStartTime = getMasterTime();
    audioState.previousPlayingFile = currentPlayingFile;
    currentPlaybackState = AUDIO_STREAMING;
    unmuteAmplifier();
    return true;
  } 
  printf("[AudioState] ERROR: Failed to start decoder!\n");
  transitionToIdle();
  return false;
}

void AudioState::transitionToIdle() {
  playStartTime = 0;
  currentPlayingFile = "";

  muteAmplifier();
  setWioLedMode(LED_MODE_OFF);

  playback_printf("[AudioState] Transitioning to IDLE\n");
  
  if (mp3 && mp3->isRunning()) {
    mp3->stop();
  }
  if (wavGen && wavGen->isRunning()) {
    wavGen->stop();
  }
  if (audioOut) {
    audioOut->ClearDmaBuffer();
  }
  
  cleanupAudioSources();
  
  currentPlaybackState = AUDIO_IDLE;
  TimeSyncLoRa::setSystemState(TimeSyncLoRa::SystemState::STANDBY);
}

// -------------- Audio Loop Task -------------- //
void task_audio(void *pvParameters) {
  initAudioMutex();
  for (;;) {
    bool localStop = false;
    bool localPending = false;
    char localFilename[256] = {0};
    uint32_t localStartTime = 0;
    uint32_t localDurationMs = 0;

    if (audioMutex && xSemaphoreTake(audioMutex, 0) == pdTRUE) {
      if (stopRequestPending) {
        Serial.println("[Playback] task_audio detected stopRequestPending = true");
        localStop = true;
        stopRequestPending = false;
      }
      if (playRequest.pending) {
        Serial.printf("[Playback] task_audio detected playRequest.pending = true for %s\n", playRequest.filename);
        localPending = true;
        playRequest.pending = false;
        strncpy(localFilename, (const char*)playRequest.filename, sizeof(localFilename) - 1);
        localFilename[sizeof(localFilename) - 1] = '\0';
        localStartTime = playRequest.startTime;
        localDurationMs = playRequest.duration_ms;
      }
      xSemaphoreGive(audioMutex);
    }

    if (localStop) {
      audioState.transitionToIdle();
    }
    if (localPending) {
      audioState.transitionToReady(localFilename, localStartTime, localDurationMs);
    }

    if (currentPlaybackState == AUDIO_IDLE) {
      audio_idle_state();
    } else if (currentPlaybackState == AUDIO_READY) {
      audio_ready_state();
    } else if (currentPlaybackState == AUDIO_STREAMING) {
      audio_streaming_state();
    } else {
      Serial.printf("[Playback] ERROR: Unknown audio state: %d\n", currentPlaybackState);
      audioState.transitionToIdle();
    }
    vTaskDelay(2); 
  }
}

void audio_idle_state() {
  // If there's no scheduled play events coming up, and more than 5 seconds since end of last playback, set CPU frequency to medium
  uint32_t now = getMasterTime();
  uint32_t idle_timeout_ms = 5000;
  if ( audioState.playEndTime == 0 && (now - audioState.previousEndTime > idle_timeout_ms) ) {
    if (playStartTime == 0) {
      if (TimeSyncLoRa::systemState != TimeSyncLoRa::SystemState::IDLE) {
        setCPUfreq(CPU_FCK_MED);
      }
    }
  }
  // Yield to RTOS in idle state (at least 1 tick).
  vTaskDelay(1); 
}

void audio_ready_state() {
  uint32_t masterTime = getMasterTime();

  if (playStartTime != 0) {
    if (masterTime < playStartTime) {
      if (audioOut) {
        const uint32_t silence_duration_ms = 10; 
        if(!audioOut->WriteSilence_ms(silence_duration_ms)){
          Serial.printf("[AudioState] ERROR: Failed to write silence. Aborting playback.\n");
          audioState.transitionToIdle();
          return;
        }
        vTaskDelay(1);
      } else {
        Serial.printf("[AudioState] ERROR: No audio output found. Cannot write silence. Aborting playback.\n");
        audioState.transitionToIdle();
        return;
      }
    } else {
      audioState.transitionToStreaming();
    }
  } else {
    Serial.printf("[AudioState] ERROR: No valid time for audio playback available. Aborting playback.\n");
    audioState.transitionToIdle();
  }
}

void audio_streaming_state() {
  uint32_t now = getMasterTime();
  if (audioState.playEndTime != 0) {
    if (now >= audioState.playEndTime) {
      audioState.previousStartTime = playStartTime;
      audioState.previousEndTime = now;
      audioState.transitionToIdle();
      return;
    }
  }
  
  if (mp3 && mp3->isRunning()) {
    if (mp3->loop()) {
      vTaskDelay(1); 
      return;
    } else {
      uint32_t end_time = getMasterTime();
      uint32_t start_time = playStartTime;
      audioState.previousStartTime = playStartTime;
      audioState.previousEndTime = end_time;
      audioState.transitionToIdle();
      playback_printf("[Playback] Finished playing. Duration: %lu ms\n", end_time - start_time);
      return;
    }
  } else if (wavGen && wavGen->isRunning()) {
    if (!wavGen->loop()) {
      uint32_t end_time = getMasterTime();
      playback_printf("[Playback] WAV/LPCM stream finished.\n");
      audioState.previousStartTime = playStartTime;
      audioState.previousEndTime = end_time;
      audioState.transitionToIdle();
      return; 
    }
  } else {
    Serial.printf("[AudioState] ERROR: No stream/generator available. Aborting playback.\n");
    audioState.transitionToIdle();
  }
}

// -------------- Audio Controls -------------- //
void stopAudioStreams() {
  stopRequestPending = true;
}

void initAudioMutex() {
  if (audioMutex == nullptr) {
    audioMutex = xSemaphoreCreateMutex();
    Serial.printf("[Audio] Mutex initialized: %p\n", audioMutex);
  }
}

void playTestTone() {
  playback_printf("[Playback] Requesting continuous sine wave generator...\n");
  initAudioMutex();
  if (audioMutex && xSemaphoreTake(audioMutex, portMAX_DELAY) == pdTRUE) {
    strncpy(playRequest.filename, "TEST_TONE", sizeof(playRequest.filename) - 1);
    playRequest.filename[sizeof(playRequest.filename) - 1] = '\0';
    playRequest.startTime = 0;
    playRequest.duration_ms = 0;
    playRequest.pending = true;
    xSemaphoreGive(audioMutex);
  }
}

void printSoundFiles() {
  Serial.printf("[Catalog] Total files found: %d\n", mp3Files.size());
  for (int i = 0; i < mp3Files.size(); i++) {
    Serial.printf("  [%d]: %s\n", i+1, mp3Files[i].c_str());
  }
}

void playSound(const String& targetFile, uint32_t delay_ms) {
  stopAudioStreams();
  uint32_t absoluteTime = getMasterTime() + delay_ms;
  playback_printf("[Playback] Requesting: /%s relative delay: %u (absolute start: %u)\n", targetFile.c_str(), delay_ms, absoluteTime);
  initAudioMutex();
  if (audioMutex && xSemaphoreTake(audioMutex, portMAX_DELAY) == pdTRUE) {
    strncpy(playRequest.filename, targetFile.c_str(), sizeof(playRequest.filename) - 1);
    playRequest.filename[sizeof(playRequest.filename) - 1] = '\0';
    playRequest.startTime = absoluteTime;
    playRequest.duration_ms = 0;
    playRequest.pending = true;
    xSemaphoreGive(audioMutex);
  }
}

void playScheduledSound(const String& targetFile, uint32_t absoluteStartTime) {
  stopAudioStreams();
  playback_printf("[Playback] Requesting scheduled: /%s at %u\n", targetFile.c_str(), absoluteStartTime);
  initAudioMutex();
  if (audioMutex && xSemaphoreTake(audioMutex, portMAX_DELAY) == pdTRUE) {
    strncpy(playRequest.filename, targetFile.c_str(), sizeof(playRequest.filename) - 1);
    playRequest.filename[sizeof(playRequest.filename) - 1] = '\0';
    playRequest.startTime = absoluteStartTime;
    playRequest.duration_ms = 0;
    playRequest.pending = true;
    xSemaphoreGive(audioMutex);
  }
}

void playRandomSound() {
  String target = getRandomNonSystemFile();
  if (target != "") {
    playSound(target);
  } else {
    playback_printf("[Playback] No non-system MP3 files in library!\n");
  }
}

void playRandomSoundFromFolder(const String& folderName) {
  String target = getRandomFileFromFolder(folderName);
  if (target != "") {
    playSound(target);
  } else {
    playback_printf("[Playback] No MP3 files found in folder: %s\n", folderName.c_str());
  }
}

void playRandomAudioFile(const String& prefix) {
  playSound(prefix);
}

void playSoundFromURL(const String& url) {
  printf("[Playback] Requesting URL Stream: '%s'\n", url.c_str());
  initAudioMutex();
  if (audioMutex && xSemaphoreTake(audioMutex, portMAX_DELAY) == pdTRUE) {
    strncpy(playRequest.filename, url.c_str(), sizeof(playRequest.filename) - 1);
    playRequest.filename[sizeof(playRequest.filename) - 1] = '\0';
    playRequest.startTime = 0;
    playRequest.duration_ms = 0;
    playRequest.pending = true;
    xSemaphoreGive(audioMutex);
  }
}

void cleanupAudioSources() {
  if (audioFileBuffer) {
    delete audioFileBuffer;
    audioFileBuffer = nullptr;
  }
  if (audioBufferMem) {
    free(audioBufferMem);
    audioBufferMem = nullptr;
  }
  if (fileSource) {
    delete fileSource;
    fileSource = nullptr;
  }
}

uint32_t sampleRateChecker(uint32_t sampleRate) {
  const uint32_t standardRates[] = {8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 88200, 96000};
  int numRates = sizeof(standardRates) / sizeof(standardRates[0]);
  uint32_t closestRate = standardRates[0];
  uint32_t minDifference = abs((long)sampleRate - (long)standardRates[0]);
  for (int i = 1; i < numRates; i++) {
      uint32_t diff = abs((long)sampleRate - (long)standardRates[i]);
      if (diff < minDifference) {
          minDifference = diff;
          closestRate = standardRates[i];
      }
  }
  return closestRate;
}

void AudioState::printAudioState() {
  Serial.printf("--- Audio State ---\n");
  Serial.printf("Current Playback State: %d\n", currentPlaybackState);
  Serial.printf("Current Playing File:   %s\n", currentPlayingFile.c_str());
  Serial.printf("Previous Playing File:  %s\n", previousPlayingFile.c_str());
  Serial.printf("Amplifier Muted:        %s\n", ampIsMuted ? "Yes" : "No");
  Serial.printf("Tone Frequency:         %.1f Hz\n", toneFrequency);
  Serial.printf("Target Volume:          %.3f\n", targetVolume);
  Serial.printf("Play Start Time:        %u\n", playStartTime);
  Serial.printf("Play End Time:          %u\n", playEndTime);
  Serial.printf("Previous Start Time:    %u\n", previousStartTime);
  Serial.printf("Previous End Time:      %u\n", previousEndTime);
}
