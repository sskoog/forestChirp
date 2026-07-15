#ifndef AUDIO_UTILS_H
#define AUDIO_UTILS_H

#include <Arduino.h>
#include <AudioGeneratorMP3.h>
#include <AudioGeneratorWAV.h>
#include "audio_output.h"

// External global variables
extern AudioGeneratorMP3 *mp3;
extern FilteredAudioOutputI2S *out;
extern AudioGeneratorWAV *wavGen;
extern uint32_t playStartTime;
extern volatile float toneFrequency;
extern volatile float targetVolume;
extern volatile bool ampIsMuted;
extern volatile int targetPlaybackDelay_ms;
extern bool enablePlaybackDebug;
extern volatile bool audioTaskActive;


// Audio function prototypes
void stopAudioStreams();
void playTestTone();
void updateTestTone();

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
void playSound(const String& targetFile, uint8_t volume = 63);
void playSoundFromUrl(const String& url);
void playRandomSound();
void playRandomSoundFromFolder(const String& folderName);
void playRandomAudioFile(const String& prefix);
void cleanupAudioSources();
void stopAudioStreams();
uint32_t sampleRateChecker(uint32_t sampleRate);

#endif // AUDIO_UTILS_H
