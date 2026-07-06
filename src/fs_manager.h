#ifndef FS_MANAGER_H
#define FS_MANAGER_H

#include <Arduino.h>
#include <vector>

// Catalog of sound files
extern std::vector<String> mp3Files;

// Setup functions
void initFileSystem();
void scanSoundFiles();

// Playback controls
void playSound(const String& targetFile, uint8_t volume = 63);
void playRandomSound();
void cleanupAudioSources();

#endif // FS_MANAGER_H
