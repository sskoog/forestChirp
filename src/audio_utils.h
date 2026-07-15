#ifndef AUDIO_UTILS_H
#define AUDIO_UTILS_H

#include <Arduino.h>
#include <AudioGeneratorMP3.h>
#include <AudioGeneratorWAV.h>
#include "audio_output.h"

enum PlaybackState {
    AUDIO_IDLE,
    AUDIO_READY,
    AUDIO_STREAMING
};

struct AudioState {
    String currentPlayingFile;      // File path to the mp3-file to play. Reserved names: "URL", "TONE"
    String previousPlayingFile;     // File path to the mp3-file that was played previously
    volatile PlaybackState currentPlaybackState;  // State machine definition
    volatile bool ampIsMuted;       // Is the audio amplifier muted?
    volatile float toneFrequency;   // Target frequency for sine/tone generator, if enabled
    volatile float targetVolume;    // Target audio gain for all streams
    uint32_t playStartTime;         // Target Master Time to start playing current audio stream
    uint32_t playEndTime;           // End time of current audio playback
    uint32_t previousStartTime;     // Last time audio was played (end of stream), Master Time
    uint32_t previousEndTime;       // End time of last audio playback

    bool transitionToReady(const String& source, uint32_t startTime = 0, uint32_t duration_ms = 0);
    bool transitionToStreaming();
    void transitionToIdle();
    void printAudioState();
};



extern AudioState audioState;

// Macros for backward-compatibility with other modules
#define currentPlayingFile      (audioState.currentPlayingFile)
#define currentPlaybackState    (audioState.currentPlaybackState)
#define ampIsMuted              (audioState.ampIsMuted)
#define toneFrequency           (audioState.toneFrequency)
#define targetVolume            (audioState.targetVolume)
#define out                     audioOut
#define playStartTime           (audioState.playStartTime)


extern FilteredAudioOutputI2S *audioOut; // I2S audio output class
extern AudioGeneratorMP3 *mp3; // mp3 decoder
extern AudioGeneratorWAV *wavGen; // wav decoder
extern volatile int targetPlaybackDelay_ms;
extern bool enablePlaybackDebug;
//extern volatile bool audioTaskActive;


// Audio function prototypes
void stopAudioStreams();
void playTestTone();

// Amplifier control functions 
void muteAmplifier();
void unmuteAmplifier();

// Volume control functions
float getTargetVolume_log();
int getTargetVolume_pct();
void setTargetVolume_log(float vol);
void setTargetVolume_pct(int pct);

// Audio state machine function
void handleAudioState();
uint32_t getMasterTime();

// Playback controls
void scanSoundFiles();
void printSoundFiles();
void playSound(const String& targetFile, uint32_t delay_ms = LORA_DEFAULT_PLAYBACK_DELAY_MS);
void playScheduledSound(const String& targetFile, uint32_t absoluteStartTime);
void playSoundFromURL(const String& url);
void playRandomSound();
void playRandomSoundFromFolder(const String& folderName);
void playRandomAudioFile(const String& prefix);
void cleanupAudioSources();
void stopAudioStreams();
void initAudioMutex();
uint32_t sampleRateChecker(uint32_t sampleRate);

#endif // AUDIO_UTILS_H
