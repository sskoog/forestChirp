#ifndef FS_MANAGER_H
#define FS_MANAGER_H

#include <Arduino.h>
#include <vector>

// Catalog of sound files
extern std::vector<String> mp3Files;
extern String currentPlayingFile;

// Playback State Machine states
enum PlaybackState {
    PLAYSTATE_IDLE,
    PLAYSTATE_DECODING,     // MP3 stream actively decoding
    PLAYSTATE_AMP_MUTE      // Trailing silence (40 ms) before muting & stopping
};

extern volatile PlaybackState currentPlaybackState;

// Setup functions
bool initFileSystem();
void printSoundFiles();

// Playback controls
void playSound(const String& targetFile, uint8_t volume = 63);
void playRandomSound();
void cleanupAudioSources();
void handleAudioState();
void stopAudioStreams();

#endif // FS_MANAGER_H
