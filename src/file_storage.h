#ifndef FILE_STORAGE_H
#define FILE_STORAGE_H

#include <Arduino.h>
#include <vector>
#include <AudioFileSource.h>

// Catalog of sound files
extern std::vector<String> mp3Files;
extern String currentPlayingFile;
extern bool psramOk;

// Playback State Machine states
enum PlaybackState {
    PLAYSTATE_IDLE,
    PLAYSTATE_DECODING,     // MP3 stream actively decoding
    PLAYSTATE_AMP_MUTE      // Trailing silence (40 ms) before muting & stopping
};

extern volatile PlaybackState currentPlaybackState;

// Storage volume types
enum StorageVolume {
    VOLUME_FLASH,
    VOLUME_PSRAM,
    VOLUME_NONE
};

// Initialize file systems and PSRAM storage
bool initFileStorage();

// Scan files from both Flash and PSRAM into the global mp3Files catalog
void scanSoundFiles();

// Prints catalog of files in both storages to Serial console, grouped by category/theme
void printStorageCatalog();

// Checks if a file exists on either storage
bool hasFile(const String& filename);

// Open file source for playback, automatically locating the file in PSRAM or Flash.
// Return pointer to AudioFileSource (caller is responsible for deleting it) or nullptr if not found or invalid.
AudioFileSource* openAudioFile(const String& filename);
AudioFileSource* openRandomAudioFile(const String& startString);
AudioFileSource* openRadnomAudioFile(const String& startString);

// Returns the category/theme folder name parsed from the file path
String getFileCategory(const String& filename);

// Returns a random file filename that does not belong to the "system" category
String getRandomNonSystemFile();

// Returns a random file filename from a specific folder name (case-insensitive)
String getRandomFileFromFolder(const String& folderName);

// Dynamic PSRAM file operations
bool writePsramFile(const String& filename, const uint8_t* data, size_t size);
bool deletePsramFile(const String& filename);
void clearPsramStorage();

// Explicitly validates the integrity of all PSRAM contents using stored checksums
bool validatePsramIntegrity();

#endif // FILE_STORAGE_H
