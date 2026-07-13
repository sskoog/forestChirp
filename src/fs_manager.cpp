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


