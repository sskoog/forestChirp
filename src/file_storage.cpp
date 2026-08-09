#include "file_storage.h"
#include "config.h"
#include <LittleFS.h>
#if (ENABLE_SD_CARD == 1)
#include <SD.h>
#include <SPI.h>
#include <AudioFileSourceFS.h>
#endif
#include <AudioFileSourceLittleFS.h>
#include <AudioFileSourcePROGMEM.h>
#include "time_sync_lora.h"

#if (ENABLE_SD_CARD == 1)
// Define helper wrapper class for thread-safe SD card file source operations
class AudioFileSourceMutex : public AudioFileSource {
private:
    AudioFileSource* _source;
    SemaphoreHandle_t _mutex;
public:
    AudioFileSourceMutex(AudioFileSource* source, SemaphoreHandle_t mutex)
        : _source(source), _mutex(mutex) {}
    
    virtual ~AudioFileSourceMutex() {
        if (_source) {
            if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
            delete _source;
            if (_mutex) xSemaphoreGive(_mutex);
        }
    }
    
    virtual bool open(const char *filename) override {
        if (!_source) return false;
        if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
        bool res = _source->open(filename);
        if (_mutex) xSemaphoreGive(_mutex);
        return res;
    }
    
    virtual uint32_t read(void *data, uint32_t len) override {
        if (!_source) return 0;
        
        uint8_t* byteData = (uint8_t*)data;
        uint32_t totalBytesRead = 0;
        const uint32_t maxChunk = 512; // Match SD sector size to avoid extra sector read overhead
        
        while (totalBytesRead < len) {
            uint32_t bytesToRead = len - totalBytesRead;
            if (bytesToRead > maxChunk) {
                bytesToRead = maxChunk;
            }
            
            if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
            uint32_t bytesRead = _source->read(byteData + totalBytesRead, bytesToRead);
            if (_mutex) xSemaphoreGive(_mutex);
            
            if (bytesRead == 0) {
                break; // EOF or read error
            }
            totalBytesRead += bytesRead;
            
            if (totalBytesRead < len) {
                vTaskDelay(0); // Yield to allow higher-priority SPI tasks (like LoRa update) to preempt
            }
        }
        return totalBytesRead;
    }
    
    virtual uint32_t readNonBlock(void *data, uint32_t len) override {
        if (!_source) return 0;
        
        uint8_t* byteData = (uint8_t*)data;
        uint32_t totalBytesRead = 0;
        const uint32_t maxChunk = 512; // Match SD sector size to avoid extra sector read overhead
        
        while (totalBytesRead < len) {
            uint32_t bytesToRead = len - totalBytesRead;
            if (bytesToRead > maxChunk) {
                bytesToRead = maxChunk;
            }
            
            if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
            uint32_t bytesRead = _source->readNonBlock(byteData + totalBytesRead, bytesToRead);
            if (_mutex) xSemaphoreGive(_mutex);
            
            if (bytesRead == 0) {
                break; // EOF or read error
            }
            totalBytesRead += bytesRead;
            
            if (totalBytesRead < len) {
                vTaskDelay(0); // Yield to allow higher-priority SPI tasks (like LoRa update) to preempt
            }
        }
        return totalBytesRead;
    }
    
    virtual bool seek(int32_t pos, int dir) override {
        if (!_source) return false;
        if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
        bool res = _source->seek(pos, dir);
        if (_mutex) xSemaphoreGive(_mutex);
        return res;
    }
    
    virtual bool close() override {
        if (!_source) return false;
        if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
        bool res = _source->close();
        if (_mutex) xSemaphoreGive(_mutex);
        return res;
    }
    
    virtual bool isOpen() override {
        if (!_source) return false;
        if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
        bool res = _source->isOpen();
        if (_mutex) xSemaphoreGive(_mutex);
        return res;
    }
    
    virtual uint32_t getSize() override {
        if (!_source) return 0;
        if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
        uint32_t res = _source->getSize();
        if (_mutex) xSemaphoreGive(_mutex);
        return res;
    }
    
    virtual uint32_t getPos() override {
        if (!_source) return 0;
        if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
        uint32_t res = _source->getPos();
        if (_mutex) xSemaphoreGive(_mutex);
        return res;
    }
    
    virtual bool loop() override {
        if (!_source) return true;
        if (_mutex) xSemaphoreTake(_mutex, portMAX_DELAY);
        bool res = _source->loop();
        if (_mutex) xSemaphoreGive(_mutex);
        return res;
    }
    
    virtual bool RegisterMetadataCB(AudioStatus::metadataCBFn fn, void *data) override {
        if (!_source) return false;
        return _source->RegisterMetadataCB(fn, data);
    }
    
    virtual bool RegisterStatusCB(AudioStatus::statusCBFn fn, void *data) override {
        if (!_source) return false;
        return _source->RegisterStatusCB(fn, data);
    }
};
#endif

#if (ENABLE_SD_CARD == 1)
bool sdOk = false;
#else
const bool sdOk = false;
#endif

#define PSRAM_ARENA_SIZE (6 * 1024 * 1024) // 6 MB dedicated arena in PSRAM
#define MAX_PSRAM_FILES 32

struct PsramFileEntry {
    char filename[64];
    uint32_t offset;
    uint32_t size;
    uint32_t checksum;
};

struct PsramHeader {
    uint32_t magic;
    uint32_t count;
    uint32_t usedBytes;
    uint32_t integrityCheck;
};

// Global catalog lists
std::vector<String> mp3Files;

static uint8_t* arena_base = nullptr;
bool psramOk = false;

// Non-destructive memory verification (BIST)
bool verifyPsramHardware() {
#if (ENABLE_PSRAM == 1)
    if (!psramInit()) {
        return false;
    }
    
    // Allocate small 4KB test block in PSRAM
    uint8_t* test_ptr = (uint8_t*)heap_caps_malloc(4096, MALLOC_CAP_SPIRAM);
    if (!test_ptr) {
        return false;
    }
    
    // Test write/read patterns to verify signal integrity
    bool test_success = true;
    uint8_t patterns[] = { 0x55, 0xAA, 0x00, 0xFF };
    for (uint8_t pat : patterns) {
        memset(test_ptr, pat, 4096);
        for (int i = 0; i < 4096; i++) {
            if (test_ptr[i] != pat) {
                test_success = false;
                break;
            }
        }
        if (!test_success) break;
    }
    
    heap_caps_free(test_ptr);
    return test_success;
#else
    return false;
#endif
}

bool initFileStorage() {
    // 1. Initialize LittleFS flash filesystem
    bool fsOk = LittleFS.begin(false);
    if (!fsOk) {
        fsOk = LittleFS.begin(true);
    }
    if (!fsOk) {
        Serial.println("[FileStorage] Error: Failed to mount LittleFS!");
    }

    // 2. Initialize PSRAM and allocate the dedicated audio arena
    psramOk = verifyPsramHardware();
    if (psramOk) {
        size_t totalPsram = ESP.getPsramSize();
        Serial.printf("[FileStorage] PSRAM Verified Healthy: %u kB\n", totalPsram / 1024);
        
        arena_base = (uint8_t*)heap_caps_malloc(PSRAM_ARENA_SIZE, MALLOC_CAP_SPIRAM);
        if (arena_base != nullptr) {
            Serial.printf("[FileStorage] Allocated %u MB Audio Arena in PSRAM at %p\n", 
                          PSRAM_ARENA_SIZE / (1024 * 1024), arena_base);
            
            // Check magic key to see if files survived a warm reset
            PsramHeader* header = (PsramHeader*)arena_base;
            if (header->magic == 0xF05C4129 && header->count <= MAX_PSRAM_FILES) {
                Serial.println("[FileStorage] PSRAM magic matched. Checking data integrity...");
                if (validatePsramIntegrity()) {
                    Serial.printf("[FileStorage] PSRAM integrity verified. Restored %u files.\n", header->count);
                } else {
                    Serial.println("[FileStorage] PSRAM integrity validation failed. Formatting arena...");
                    clearPsramStorage();
                }
            } else {
                Serial.println("[FileStorage] PSRAM magic mismatched or uninitialized. Formatting arena...");
                clearPsramStorage();
            }
        } else {
            Serial.println("[FileStorage] Error: Failed to allocate PSRAM audio arena!");
        }
    } else {
        Serial.println("[FileStorage] Error: PSRAM chip not found or not initialized!");
    }

    // 3. Initialize SD card filesystem with fail-safe retries (up to 2 attempts)
#if (ENABLE_SD_CARD == 1)
    sdOk = false;
    const int maxRetries = 2;
    for (int attempt = 1; attempt <= maxRetries; attempt++) {
        Serial.printf("[FileStorage] Attempting Micro-SD card mount (Attempt %d/%d)...\n", attempt, maxRetries);
        if (spiMutex != nullptr) {
            xSemaphoreTake(spiMutex, portMAX_DELAY);
        }
        pinMode(SD_CS_PIN, OUTPUT);
        digitalWrite(SD_CS_PIN, HIGH);
        
        bool mounted = SD.begin(SD_CS_PIN, SPI, 4000000); // 4 MHz for safety in shared SPI bus
        if (mounted) {
            sdOk = true;
            if (spiMutex != nullptr) {
                xSemaphoreGive(spiMutex);
            }
            Serial.println("[FileStorage] Micro-SD card mounted successfully.");
            break;
        } else {
            // Unmount and clean up SPI structures before retrying
            SD.end();
            pinMode(SD_CS_PIN, INPUT_PULLUP);
            if (spiMutex != nullptr) {
                xSemaphoreGive(spiMutex);
            }
            Serial.printf("[FileStorage] Warning: Micro-SD card init attempt %d/%d failed (card not present or unreadable).\n", attempt, maxRetries);
            if (attempt < maxRetries) {
                vTaskDelay(pdMS_TO_TICKS(50));
            }
        }
    }
    if (!sdOk) {
        Serial.println("[FileStorage] Warning: Micro-SD card initialization failed after 2 retries. Reverting to Flash storage (LittleFS) only.");
    }
#endif

    scanSoundFiles();
    return fsOk;
}

void scanSoundFiles() {
    mp3Files.clear();

    // 1. Scan PSRAM files first (so they are indexed)
    if (arena_base != nullptr) {
        PsramHeader* header = (PsramHeader*)arena_base;
        PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
        for (uint32_t i = 0; i < header->count; i++) {
            String name = String(fileTable[i].filename);
            if (name.startsWith("/")) {
                name = name.substring(1);
            }
            mp3Files.push_back(name);
        }
    }

    // Helper function for recursive folder scanning
    struct DirScanner {
        static void scan(fs::FS &fs, const String& path, std::vector<String>& filesList) {
            String cleanPath = path;
            if (!cleanPath.startsWith("/")) {
                cleanPath = "/" + cleanPath;
            }
            File dir = fs.open(cleanPath);
            if (!dir) return;
            
            File file = dir.openNextFile();
            while (file) {
                String rawName = String(file.name());
                String absolutePath = rawName;
                if (!absolutePath.startsWith("/")) {
                    String parent = cleanPath;
                    if (!parent.endsWith("/")) {
                        parent += "/";
                    }
                    absolutePath = parent + rawName;
                }
                
                if (file.isDirectory()) {
                    scan(fs, absolutePath, filesList);
                } else {
                    if (absolutePath.endsWith(".mp3")) {
                        String name = absolutePath;
                        if (name.startsWith("/")) {
                            name = name.substring(1);
                        }
                        
                        // Prevent duplicate entries (PSRAM files override/shadow Flash ones)
                        bool duplicate = false;
                        for (const auto& existing : filesList) {
                            if (existing.equals(name)) {
                                duplicate = true;
                                break;
                            }
                        }
                        if (!duplicate) {
                            filesList.push_back(name);
                        }
                    }
                }
                file = dir.openNextFile();
            }
        }
    };

    // 2. Scan LittleFS Flash files recursively
    DirScanner::scan(LittleFS, "/", mp3Files);

    // 3. Scan SD card files recursively
#if (ENABLE_SD_CARD == 1)
    if (sdOk) {
        if (spiMutex != nullptr) {
            xSemaphoreTake(spiMutex, portMAX_DELAY);
        }
        DirScanner::scan(SD, "/", mp3Files);
        if (spiMutex != nullptr) {
            xSemaphoreGive(spiMutex);
        }
    }
#endif
}

String getFileCategory(const String& filename) {
    String name = filename;
    if (name.startsWith("/")) {
        name = name.substring(1);
    }

    // 1. If it has a slash, use the directory structure (emulating folders)
    int slashIdx = name.indexOf('/');
    if (slashIdx != -1) {
        return name.substring(0, slashIdx);
    }

    // 2. If it has a hyphen, use the prefix before the hyphen (emulating folders from flat naming)
    int hyphenIdx = name.indexOf('-');
    if (hyphenIdx != -1) {
        String cat = name.substring(0, hyphenIdx);
        cat.trim();
        if (cat.length() > 0) {
            return cat;
        }
    }

    return "general";
}

static int getRandomIndex(int max) {
    if (max <= 0) return 0;
    uint32_t entropy = esp_random() ^ micros();
    return entropy % max;
}

String getRandomNonSystemFile() {
    std::vector<String> candidates;
    for (const auto& file : mp3Files) {
        if (!getFileCategory(file).equalsIgnoreCase("SYSTEM")) {
            candidates.push_back(file);
        }
    }
    if (candidates.empty()) {
        return "";
    }
    int idx = getRandomIndex(candidates.size());
    return candidates[idx];
}

String getRandomFileFromFolder(const String& folderName) {
    std::vector<String> candidates;
    for (const auto& file : mp3Files) {
        if (getFileCategory(file).equalsIgnoreCase(folderName)) {
            candidates.push_back(file);
        }
    }
    if (candidates.empty()) {
        return "";
    }
    int idx = getRandomIndex(candidates.size());
    return candidates[idx];
}

void printStorageCatalog() {
    Serial.println("\n=========================================");
    Serial.println("           AUDIO STORAGE CATALOG         ");
    Serial.println("=========================================");

    // Group files by category
    std::vector<String> categories;
    for (const auto& file : mp3Files) {
        String cat = getFileCategory(file);
        bool exists = false;
        for (const auto& c : categories) {
            if (c.equals(cat)) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            categories.push_back(cat);
        }
    }

    // Print files by category
    for (const auto& cat : categories) {
        Serial.printf("\n--- Folder/Theme: [%s] ---\n", cat.c_str());
        for (const auto& file : mp3Files) {
            if (getFileCategory(file).equals(cat)) {
                String sourceStr = "Flash";
                String standardized = file.startsWith("/") ? file : "/" + file;
                if (arena_base != nullptr) {
                    PsramHeader* header = (PsramHeader*)arena_base;
                    PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
                    for (uint32_t i = 0; i < header->count; i++) {
                        if (standardized.equals(fileTable[i].filename)) {
                            sourceStr = "PSRAM";
                            break;
                        }
                    }
                }
                
                size_t fileSize = 0;
                if (sourceStr == "PSRAM") {
                    PsramHeader* header = (PsramHeader*)arena_base;
                    PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
                    for (uint32_t i = 0; i < header->count; i++) {
                        if (standardized.equals(fileTable[i].filename)) {
                            fileSize = fileTable[i].size;
                            break;
                        }
                    }
                } else {
                    File f = LittleFS.open(standardized, "r");
                    if (f) {
                        fileSize = f.size();
                        f.close();
                    }
                }
                
                int fileSizeKB = (int)((fileSize + 512) / 1024);
                Serial.printf("  - %s (%d kB) [%s]\n", file.c_str(), fileSizeKB, sourceStr.c_str());
            }
        }
    }
    
    Serial.println("\n-----------------------------------------");
    if (arena_base != nullptr) {
        PsramHeader* header = (PsramHeader*)arena_base;
        Serial.printf("PSRAM Volume: %u KB used / %u KB free\n",
                      header->usedBytes / 1024, (PSRAM_ARENA_SIZE - header->usedBytes) / 1024);
    } else {
        Serial.println("PSRAM Volume: Offline/Not Initialized");
    }
    Serial.println("=========================================\n");
}

bool hasFile(const String& filename) {
    String standardized = filename.startsWith("/") ? filename : "/" + filename;
    
    // Check PSRAM
    if (arena_base != nullptr) {
        PsramHeader* header = (PsramHeader*)arena_base;
        PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
        for (uint32_t i = 0; i < header->count; i++) {
            if (standardized.equals(fileTable[i].filename)) {
                return true;
            }
        }
    }

    // Check Flash
    if (LittleFS.exists(standardized)) {
        return true;
    }

    // Check SD Card
#if (ENABLE_SD_CARD == 1)
    if (sdOk) {
        bool exists = false;
        if (spiMutex != nullptr) {
            xSemaphoreTake(spiMutex, portMAX_DELAY);
        }
        exists = SD.exists(standardized);
        if (spiMutex != nullptr) {
            xSemaphoreGive(spiMutex);
        }
        if (exists) return true;
    }
#endif

    return false;
}

AudioFileSource* openAudioFile(const String& filename) {
    String standardized = filename.startsWith("/") ? filename : "/" + filename;

    // 1. Resolve from PSRAM first
    if (arena_base != nullptr) {
        if (validatePsramIntegrity()) {
            PsramHeader* header = (PsramHeader*)arena_base;
            PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
            for (uint32_t i = 0; i < header->count; i++) {
                if (standardized.equals(fileTable[i].filename)) {
                    uint32_t offset = fileTable[i].offset;
                    uint32_t size = fileTable[i].size;
                    
                    // Safety checks to prevent memory pointer corruption or out of bounds reads
                    uint32_t data_start = sizeof(PsramHeader) + MAX_PSRAM_FILES * sizeof(PsramFileEntry);
                    if (offset >= data_start && (offset + size) <= PSRAM_ARENA_SIZE) {
                        uint8_t* fileDataPtr = arena_base + offset;
                        Serial.printf("[FileStorage] Opening '%s' from PSRAM (%u bytes)\n", standardized.c_str(), size);
                        return new AudioFileSourcePROGMEM(fileDataPtr, size);
                    } else {
                        Serial.printf("[FileStorage] Safety Error: Corrupt offset/size in PSRAM registry for %s!\n", standardized.c_str());
                    }
                }
            }
        } else {
            Serial.println("[FileStorage] Warning: PSRAM validation failed during open request. Evicting all PSRAM files.");
            clearPsramStorage();
        }
    }

    // 2. Resolve from Flash
    if (LittleFS.exists(standardized)) {
        File f = LittleFS.open(standardized, "r");
        uint32_t fsize = f.size();
        f.close();
        Serial.printf("[FileStorage] Opening '%s' from Flash (LittleFS), size: %u bytes\n", standardized.c_str(), fsize);
        return new AudioFileSourceLittleFS(standardized.c_str());
    } else {
        // Fallback: If not found in the root, try prefixing /SYSTEM/
        String nameOnly = standardized;
        if (nameOnly.startsWith("/")) {
            nameOnly = nameOnly.substring(1);
        }
        String systemPath = "/SYSTEM/" + nameOnly;
        if (LittleFS.exists(systemPath)) {
            File f = LittleFS.open(systemPath, "r");
            uint32_t fsize = f.size();
            f.close();
            Serial.printf("[FileStorage] Opening '%s' from Flash (LittleFS, fallback to /SYSTEM/), size: %u bytes\n", systemPath.c_str(), fsize);
            return new AudioFileSourceLittleFS(systemPath.c_str());
        }
    }

    // 3. Resolve from SD Card
#if (ENABLE_SD_CARD == 1)
    if (sdOk) {
        bool sdFileExists = false;
        if (spiMutex != nullptr) {
            xSemaphoreTake(spiMutex, portMAX_DELAY);
        }
        sdFileExists = SD.exists(standardized);
        if (spiMutex != nullptr) {
            xSemaphoreGive(spiMutex);
        }

        if (sdFileExists) {
            uint32_t fsize = 0;
            if (spiMutex != nullptr) {
                xSemaphoreTake(spiMutex, portMAX_DELAY);
            }
            File f = SD.open(standardized, "r");
            if (f) {
                fsize = f.size();
                f.close();
            }
            if (spiMutex != nullptr) {
                xSemaphoreGive(spiMutex);
            }
            Serial.printf("[FileStorage] Opening '%s' from SD Card, size: %u bytes\n", standardized.c_str(), fsize);
            
            // Return mutex-protected AudioFileSource
            AudioFileSourceFS* fsSource = new AudioFileSourceFS(SD, standardized.c_str());
            return new AudioFileSourceMutex(fsSource, spiMutex);
        }
    }
#endif

    // 4. Match variety / prefix as fallback
    AudioFileSource* randomMatch = openRandomAudioFile(filename);
    if (randomMatch != nullptr) {
        return randomMatch;
    }

    // 5. Fall safe: File not found anywhere, return nullptr
    Serial.printf("[FileStorage] Error: File '%s' not found on either volume!\n", standardized.c_str());
    return nullptr;
}

AudioFileSource* openRandomAudioFile(const String& startString) {
    std::vector<String> matches;
    
    String searchStr = startString;
    if (searchStr.startsWith("/")) {
        searchStr = searchStr.substring(1);
    }
    // Strip common audio extensions to allow base prefix matching
    if (searchStr.endsWith(".mp3") || searchStr.endsWith(".wav")) {
        searchStr = searchStr.substring(0, searchStr.length() - 4);
    }
    
    for (const auto& file : mp3Files) {
        String nameOnly = file;
        int lastSlash = nameOnly.lastIndexOf('/');
        String basename = (lastSlash != -1) ? nameOnly.substring(lastSlash + 1) : nameOnly;
        
        // Match either the filename portion (basename) or the full path prefix
        if (basename.startsWith(searchStr) || nameOnly.startsWith(searchStr)) {
            matches.push_back(file);
        }
    }
    
    if (matches.empty()) {
        return nullptr;
    }
    
    int index = getRandomIndex(matches.size());
    String selected = matches[index];
    Serial.printf("[FileStorage] Variety pick for prefix '%s': '/%s' (%d match%s)\n", 
                  startString.c_str(), selected.c_str(), (int)matches.size(), matches.size() > 1 ? "es" : "");
    
    // Call openAudioFile recursively with the selected file's full path.
    // This resolves directly in Phase 2 on the next call, preventing infinite recursion.
    return openAudioFile(selected);
}

bool writePsramFile(const String& filename, const uint8_t* data, size_t size) {
    if (arena_base == nullptr) return false;
    if (filename.length() >= 64) {
        Serial.println("[FileStorage] Error: Filename exceeds 63 characters.");
        return false;
    }

    PsramHeader* header = (PsramHeader*)arena_base;
    PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
    uint32_t data_start = sizeof(PsramHeader) + MAX_PSRAM_FILES * sizeof(PsramFileEntry);

    String standardized = filename.startsWith("/") ? filename : "/" + filename;

    // Overwrite existing duplicate file
    for (uint32_t i = 0; i < header->count; i++) {
        if (standardized.equals(fileTable[i].filename)) {
            Serial.printf("[FileStorage] Overwriting duplicate file '%s' in PSRAM.\n", standardized.c_str());
            deletePsramFile(standardized);
            break;
        }
    }

    if (header->count >= MAX_PSRAM_FILES) {
        Serial.println("[FileStorage] Error: Maximum PSRAM file registry count reached.");
        return false;
    }

    uint32_t freeSpaceOffset = data_start + header->usedBytes;
    if (freeSpaceOffset + size > PSRAM_ARENA_SIZE) {
        Serial.println("[FileStorage] Error: Insufficient free space in PSRAM arena.");
        return false;
    }

    // Copy to dynamic location
    uint8_t* destPtr = arena_base + freeSpaceOffset;
    memcpy(destPtr, data, size);

    // Calculate sum checksum
    uint32_t checksum = 0;
    for (size_t i = 0; i < size; i++) {
        checksum += data[i];
    }

    // Add entry
    PsramFileEntry& entry = fileTable[header->count];
    strncpy(entry.filename, standardized.c_str(), 63);
    entry.filename[63] = '\0';
    entry.offset = freeSpaceOffset;
    entry.size = size;
    entry.checksum = checksum;

    // Update header
    header->count++;
    header->usedBytes += size;
    header->integrityCheck = header->count ^ header->usedBytes;

    Serial.printf("[FileStorage] Wrote '%s' (%u bytes) to PSRAM.\n", standardized.c_str(), size);
    scanSoundFiles();
    return true;
}

bool deletePsramFile(const String& filename) {
    if (arena_base == nullptr) return false;

    PsramHeader* header = (PsramHeader*)arena_base;
    PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
    uint32_t data_start = sizeof(PsramHeader) + MAX_PSRAM_FILES * sizeof(PsramFileEntry);

    String standardized = filename.startsWith("/") ? filename : "/" + filename;

    int targetIdx = -1;
    for (uint32_t i = 0; i < header->count; i++) {
        if (standardized.equals(fileTable[i].filename)) {
            targetIdx = i;
            break;
        }
    }

    if (targetIdx == -1) {
        return false;
    }

    uint32_t fileOffset = fileTable[targetIdx].offset;
    uint32_t fileSize = fileTable[targetIdx].size;

    // Shift file data left in the contiguous memory block (compaction) to prevent fragmentation
    uint32_t nextFileOffset = fileOffset + fileSize;
    uint32_t bytesToMove = header->usedBytes - (nextFileOffset - data_start);
    if (bytesToMove > 0) {
        memmove(arena_base + fileOffset, arena_base + nextFileOffset, bytesToMove);
    }

    // Update offsets of all shifted files in the table
    for (uint32_t i = targetIdx + 1; i < header->count; i++) {
        fileTable[i].offset -= fileSize;
    }

    // Shift file table entries left to clear target entry
    for (uint32_t i = targetIdx; i < header->count - 1; i++) {
        fileTable[i] = fileTable[i + 1];
    }
    memset(&fileTable[header->count - 1], 0, sizeof(PsramFileEntry));

    // Update header
    header->count--;
    header->usedBytes -= fileSize;
    header->integrityCheck = header->count ^ header->usedBytes;

    Serial.printf("[FileStorage] Deleted '%s' from PSRAM. Contiguous compaction complete.\n", standardized.c_str());
    scanSoundFiles();
    return true;
}

void clearPsramStorage() {
    if (arena_base == nullptr) return;

    PsramHeader* header = (PsramHeader*)arena_base;
    header->magic = 0xF05C4129;
    header->count = 0;
    header->usedBytes = 0;
    header->integrityCheck = 0;

    PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
    memset(fileTable, 0, MAX_PSRAM_FILES * sizeof(PsramFileEntry));
    scanSoundFiles();
}

bool validatePsramIntegrity() {
    if (arena_base == nullptr) return false;

    PsramHeader* header = (PsramHeader*)arena_base;
    if (header->magic != 0xF05C4129) return false;
    if (header->count > MAX_PSRAM_FILES) return false;
    if (header->integrityCheck != (header->count ^ header->usedBytes)) return false;

    PsramFileEntry* fileTable = (PsramFileEntry*)(arena_base + sizeof(PsramHeader));
    uint32_t data_start = sizeof(PsramHeader) + MAX_PSRAM_FILES * sizeof(PsramFileEntry);

    for (uint32_t i = 0; i < header->count; i++) {
        PsramFileEntry& entry = fileTable[i];

        // Sanity check offsets
        if (entry.offset < data_start || (entry.offset + entry.size) > PSRAM_ARENA_SIZE) {
            return false;
        }

        // Validate Fletcher-like checksum
        uint32_t calcSum = 0;
        uint8_t* ptr = arena_base + entry.offset;
        for (size_t b = 0; b < entry.size; b++) {
            calcSum += ptr[b];
        }
        if (calcSum != entry.checksum) {
            return false;
        }
    }
    return true;
}

uint32_t estimateAudioDurationMs(const String& filename) {
    String cleanPath = filename;
    if (!cleanPath.startsWith("/")) {
        cleanPath = "/" + cleanPath;
    }

    size_t fileSize = 0;
    // Check LittleFS
    if (LittleFS.exists(cleanPath)) {
        File f = LittleFS.open(cleanPath, "r");
        if (f) {
            fileSize = f.size();
            f.close();
        }
    }
    // Check SD Card
#if (ENABLE_SD_CARD == 1)
    else if (sdOk) {
        bool exists = false;
        if (spiMutex != nullptr) {
            xSemaphoreTake(spiMutex, portMAX_DELAY);
        }
        exists = SD.exists(cleanPath);
        if (spiMutex != nullptr) {
            xSemaphoreGive(spiMutex);
        }

        if (exists) {
            if (spiMutex != nullptr) {
                xSemaphoreTake(spiMutex, portMAX_DELAY);
            }
            File f = SD.open(cleanPath, "r");
            if (f) {
                fileSize = f.size();
                f.close();
            }
            if (spiMutex != nullptr) {
                xSemaphoreGive(spiMutex);
            }
        }
    }
#endif

    if (fileSize == 0) {
        // Fallback default: 5 seconds
        Serial.printf("[FileStorage] Could not estimate file size of file '%s'. Using 5.0 s default.\n", cleanPath.c_str());
        return 5000;
    }

    // Estimate based on 128 kbps (16 KB/s) + 500 ms safety buffer
    uint32_t durationMs = (fileSize / 16) + 500;
    if (durationMs < 1500) {
        durationMs = 1500;
    }
    return durationMs;
}
