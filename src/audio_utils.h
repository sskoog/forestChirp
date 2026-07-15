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
    String currentPlayingFile;
    volatile PlaybackState currentPlaybackState;
    volatile bool ampIsMuted;
    volatile float toneFrequency;
    volatile float targetVolume;
    FilteredAudioOutputI2S *audioOut;
    uint32_t playStartTime;
    unsigned long lastPlaybackTime;

    bool transitionToReady(const String& source, bool isURL = false);
    bool transitionToStreaming();
    void transitionToIdle();
};

extern AudioState audioState;

// Macros for backward-compatibility with other modules
#define currentPlayingFile      (audioState.currentPlayingFile)
#define currentPlaybackState    (audioState.currentPlaybackState)
#define ampIsMuted              (audioState.ampIsMuted)
#define toneFrequency           (audioState.toneFrequency)
#define targetVolume            (audioState.targetVolume)
#define out                     (audioState.audioOut)
#define playStartTime           (audioState.playStartTime)
#define lastPlaybackTime        (audioState.lastPlaybackTime)

extern AudioGeneratorMP3 *mp3;
extern AudioGeneratorWAV *wavGen;
extern volatile int targetPlaybackDelay_ms;
extern bool enablePlaybackDebug;
extern volatile bool audioTaskActive;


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

// Playback controls
void scanSoundFiles();
void printSoundFiles();
void playSound(const String& targetFile);
void playSoundFromURL(const String& url);
void playRandomSound();
void playRandomSoundFromFolder(const String& folderName);
void playRandomAudioFile(const String& prefix);
void cleanupAudioSources();
void stopAudioStreams();
uint32_t sampleRateChecker(uint32_t sampleRate);

#endif // AUDIO_UTILS_H
