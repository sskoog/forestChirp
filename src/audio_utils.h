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
extern volatile int targetPlaybackDelayMs;


// Audio function prototypes
void stopAudioStreams();
void playTestTone();
void updateTestTone();
void muteAmplifier();
void unmuteAmplifier();
float getTargetVolume_log();
int getTargetVolume_pct();
void setTargetVolume_log(float vol);
void setTargetVolume_pct(int pct);

#endif // AUDIO_UTILS_H
