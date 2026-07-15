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

// External variables
extern unsigned long lastPlaybackTime;

// Sine wave generator parameters
volatile float toneFrequency = 444.0f;
volatile float targetVolume = VOLUME_DEFAULT;
volatile int targetPlaybackDelay_ms = LORA_DEFAULT_PLAYBACK_DELAY_MS;  // (ms) delay from LORA-trigger received to audio playback 

// Keep track of power amplifier mute status, since the MUTE signal is shared with Vbat voltage reading through ADC
volatile bool ampIsMuted = true;

// Audio decoder & output pointers
AudioGeneratorMP3 *mp3 = nullptr;
FilteredAudioOutputI2S *out = nullptr;

// Current playback information
String currentPlayingFile = "";  // Filename of currently playing (local) file
volatile PlaybackState currentPlaybackState = PLAYSTATE_IDLE;
volatile bool audioTaskActive = false;  // Tells task_audio if it should decode audio

// Audio sources
AudioFileSource *fileSource = nullptr;
// Audio streaming object (without internal memory space)
AudioFileSourceBuffer *audioFileBuffer = nullptr;
// Manually allocated memory buffer for the ESPAudio library and feed into audioFileBuffer
static uint8_t* audioBufferMem = nullptr;  


// Print out optional detailed playback info for debugging
bool enablePlaybackDebug = false;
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
      // Free memory of prior buffer if it exists
      free(audioBufferMem);
      audioBufferMem = nullptr;
    }
    
    audioBufferMem = (uint8_t*)malloc(size);
    if (audioBufferMem) {
      // Successful memory allocation
      playback_printf("[Playback] Allocated %d bytes in SRAM for audio buffer\n", size);
      return new AudioFileSourceBuffer(src, audioBufferMem, size);
    } else {
      // Memory allocation failed
      playback_printf("[Playback] WARNING: Failed to allocate memory for custom buffer, using default.\n");
      return new AudioFileSourceBuffer(src, size);
    }
}


// Test Tone components
AudioGeneratorWAV *wavGen = nullptr;
/**
 * EndlessSineSource & AudioGeneratorWAV Architecture:
 * 
 * 1. EndlessSineSource (Data Generator):
 *    Inherits from AudioFileSource (which normally reads files). It generates an infinite 
 *    in-memory WAV file dynamically.
 *    - Constructor parameter sampleRate supports arbitrary frequencies (e.g. 11025, 22050, 32000, 44100 Hz).
 *    - HARD-WIRED FOR MONO OUTPUT (1 channel) and 16-bit depth PCM samples.
 *    - toneFrequency is in Hertz (Hz).
 *    - phase is in radians [0, 2*PI].
 *    - The read() function outputs the pre-synthesized WAV header for the first 44 bytes read.
 *      For all subsequent bytes, it uses sinf() to calculate real-time sine wave samples.
 */
uint32_t sampleRateChecker(uint32_t sampleRate) {
  // Round an audio sample rate to the nearest standard sample rate.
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
                    
                    // toneFrequency parameter is in Hertz (Hz)
                    // phase parameter is updated in radians [0, 2*PI]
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
uint32_t playStartTime = 0;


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
    // Set AMP_SD_PIN to low to mute the power amplifier
    // This will electrically put the TPA-amplifier in shutdown mode (as per datasheet)
    // This sinal is low-pass filtered in hardware on the TPA-board, it needs some milliseconds to propagate.
    // Note: Vbat sampling is NOT possible when MUTE is enabled due to HW design (pin sharing).
    pinMode(AMP_SD_PIN, OUTPUT);
    digitalWrite(AMP_SD_PIN, LOW);
    ampIsMuted = true;
}

void unmuteAmplifier() {
    // Release AMP_SD_PIN: Set as input, and external pull-up will bring it to HIGH.
    // This signal needs some milliseconds to propagate due to LP-filter on the AMP's PCB.
    // Sampling of Vbat can now be done, handled in task_adc
    pinMode(AMP_SD_PIN, INPUT);
    ampIsMuted = false;
}

void stopAudioStreams() {
  audioTaskActive = false;  // Tell task_audio to stop processing
  playScheduled = false; // Cancel any active scheduled play wait
  currentPlayingFile = "";
  currentPlaybackState = PLAYSTATE_IDLE;
  lastPlaybackTime = millis();
  muteAmplifier(); // Pull AMP mute-signal low, electrically muting the power amplifier
  setWioLedMode(LED_MODE_OFF);  // Turn off the on-board amber status LED

  if (mp3 && mp3->isRunning()) {
      mp3->stop();
  }
  if (wavGen && wavGen->isRunning()) {
      wavGen->stop();
  }
}

void playTestTone() {
  stopAudioStreams();
  cleanupAudioSources();

  if (!sineSource) {
      sineSource = new SineSource(0.0f);
  }
  if (!wavGen) {
      wavGen = new AudioGeneratorWAV();
  }
  
  // If not already scheduled (e.g. local playback), schedule it for the near future
  if (!playScheduled) {
      scheduledPlayTime = millis() + targetPlaybackDelay_ms;
      playScheduled = true;
  }
  setWioLedMode(LED_MODE_ON);
  
  playback_printf("[Playback] Starting continuous sine wave generator...\n");
  playStartTime = millis();
  wavGen->begin(sineSource, (AudioOutput*)out);
}


// Audio task: Decoding and state handling (Core 1, Priority 3)
void task_audio(void *pvParameters) {
  bool unmuted = false;
  for (;;) {
    if (audioTaskActive) {
      unmuted = false; // Reset for next playback
      if (mp3 && mp3->isRunning()) {
        // The mp3 decoder is running (enabled through mp3->begin)
        // Run one loop of decoding
        bool mp3decode = mp3->loop();
        if (!mp3decode) {
          // Decoding returned false, meaning it's the end of the mp3-file
          stopAudioStreams();
          Serial.printf("[Playback] Finished playing. Duration: %lu ms\n", 
                        millis() - playStartTime);
        }
      } else if (wavGen && wavGen->isRunning()) {
        // The wavGen decoder is running (enabled through wavGen->begin)
        // Run one loop of decoding
        bool wavGendecode = wavGen->loop();
        if (!wavGendecode) {
          // Decoding returned false, meaning it's the end of the wav-file
          stopAudioStreams();
          Serial.printf("[Playback] Finished playing. Duration: %lu ms\n", 
                        millis() - playStartTime);
        }
      } else {
        // Neither generator is running but task was marked active; stop safely
        stopAudioStreams();
      }
    } else if (playScheduled) {
      uint32_t now = millis();
      if (now < scheduledPlayTime) {
        // Unmute 20ms before the actual scheduled play time to allow amplifier bias stages to stabilize
        uint32_t unmuteTime = (scheduledPlayTime > 20) ? (scheduledPlayTime - 20) : 0;
        if (!unmuted && now >= unmuteTime) {
          unmuteAmplifier();
          unmuted = true;
        }
        // Write silence (zeros) to keep I2S clock active and stabilize the DAC
        if (out) {
          out->WriteSilence(10);
        } else {
          vTaskDelay(pdMS_TO_TICKS(10));
        }
      } else {
        // Scheduled time reached! Start decoding!
        if (!unmuted) {
          unmuteAmplifier();
          unmuted = true;
        }
        playScheduled = false; // Turn off scheduling wait
        audioTaskActive = true; // Activate MP3/WAV decoding loop
      }
    } 
    yield();  // Let FreeRTOS do other things, prevent task starvation for e.g. USB CDC serial task.
  }
}


void printSoundFiles() {
  // Print all file names in the current mp3 library
  Serial.printf("[Catalog] Total files found: %d\n", mp3Files.size());
  for (int i = 0; i < mp3Files.size(); i++) {
    Serial.printf("  [%d]: %s\n", i+1, mp3Files[i].c_str());
  }
}

void playSound(const String& targetFile) {
  // Play local file (mp3)
  // Volume is handled globally by targetVolume
  // This function will initialize the audio sources and start the playback
  audioTaskActive = false;  // Disable audio decoding in task_audio
  TimeSyncLoRa::setSystemState(TimeSyncLoRa::SystemState::PLAY);
  
  currentPlayingFile = targetFile;
  
  // Stop whatever is currently streaming
  stopAudioStreams();

  // Print the file to be played. Not used in beginning of function due to timing reasons.
  playback_printf("[Playback] Starting: /%s\n", targetFile.c_str());

  // Cleanup memory from prior streams
  cleanupAudioSources();

  fileSource = openAudioFile(targetFile);
  if (!fileSource || !fileSource->isOpen()) {
    // Catch both file opening fail and clean up after it
    playback_printf("[Playback] Error: File failed to open!\n");
    if (fileSource) {
      delete fileSource;
      fileSource = nullptr;
    }
    currentPlayingFile = "";
    playScheduled = false;
    return;
  }
  
  // Explicitly create a memory buffer for ESPAudio Library, to explicitly assign it to SRAM
  // ESPaudio will create its own buffer if none is provided.
  audioFileBuffer = createAudioBuffer(fileSource, 4096);
  
  // If not already scheduled (e.g. local playback), schedule it for the near future
  if (!playScheduled) {
      scheduledPlayTime = millis() + targetPlaybackDelay_ms;
      playScheduled = true;
  }

  // Start the MP3 decoder. This will start I2S clocks
  if ( mp3->begin(audioFileBuffer, out) ) {
    playStartTime = millis();
    currentPlaybackState = PLAYSTATE_DECODING;
    audioTaskActive = true;
    playback_printf("[Playback] MP3 decoder started.\n");
  } else {
    printf("[Playback] ERROR: Failed to start MP3 decoder for file '%s'!\n", currentPlayingFile);
    // Cancel all streaming and playback
    stopAudioStreams();
    // Clean up memory
    cleanupAudioSources();
    currentPlayingFile = "";
    playScheduled = false;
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
  audioTaskActive = false;
  currentPlayingFile = url;
  // Stop whatever streaming is going on
  stopAudioStreams();
  // Clean up memory from prior streams
  cleanupAudioSources();
  
  printf("[Playback] Starting URL Stream: %s\n", url.c_str());

  fileSource = new AudioFileSourceHTTPStream(url.c_str());
  if (!fileSource || !fileSource->isOpen()) {
    printf("[Playback] ERROR: Failed to open HTTP stream!\n");
    if (fileSource) {
      delete fileSource;
      fileSource = nullptr;
    }
    currentPlayingFile = "";
    return;
  }
  
  // Create 8 kB buffer, slightly larger than local mp3 decode, to absorb Wi-Fi latency
  audioFileBuffer = createAudioBuffer(fileSource, 8192);
  
  // If not already scheduled (e.g. local playback), schedule it for the near future
  if (!playScheduled) {
      scheduledPlayTime = millis() + targetPlaybackDelay_ms;
      playScheduled = true;
  }
  
  // Start decoder. This will start I2S clocks, amplifier still muted
  if (mp3->begin(audioFileBuffer, out)) {
    printf("[Playback] MP3 WiFi streaming decoder started.\n");
  } else {
    printf("[Playback] ERROR: Failed to start MP3 WiFi decoder!\n");
    cleanupAudioSources();
    currentPlayingFile = "";
    playScheduled = false;
    return;
  }
  
  playStartTime = millis();
  currentPlaybackState = PLAYSTATE_DECODING;
  audioTaskActive = true;
}


void cleanupAudioSources() {
  // Clean up memory from prior streams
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

