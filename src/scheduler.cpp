#include "scheduler.h"
#include "file_storage.h"
#include "time_sync_lora.h"
#include "config.h"

// External declarations from main.cpp
extern TimeSyncLoRa::NodeConfig targetNodeConfigs[5];
extern uint32_t targetPlaybackDelay_ms;
extern void setTargetVolume_pct(int pct);

namespace Scheduler {

    static std::vector<ScheduleConfig> schedules;
    static bool initialized = false;

    static uint32_t getRandomValue(uint32_t minVal, uint32_t maxVal) {
        if (minVal >= maxVal) return minVal;
        uint32_t range = (maxVal - minVal) + 1;
        uint32_t randVal = esp_random() ^ micros();
        return minVal + (randVal % range);
    }

    static int selectEligibleNode(TargetMode mode, uint8_t specificNodeId) {
        std::vector<int> candidates;

        if (mode == TARGET_SPECIFIC) {
            if (specificNodeId <= 4 && TimeSyncLoRa::isNodeOnline(specificNodeId) && !TimeSyncLoRa::isNodeBusy(specificNodeId)) {
                return specificNodeId;
            }
            return -1;
        }

        if (mode == TARGET_BROADCAST) {
            // Check if any online node is currently busy
            for (int i = 0; i < 5; i++) {
                if (TimeSyncLoRa::isNodeOnline(i) && TimeSyncLoRa::isNodeBusy(i)) {
                    return -1; // Cannot broadcast while any node is busy
                }
            }
            return 0xFF; // Broadcast eligible
        }

        int startIdx = (mode == TARGET_RANDOM_SLAVE) ? 1 : 0;
        for (int i = startIdx; i <= 4; i++) {
            if (TimeSyncLoRa::isNodeOnline(i) && !TimeSyncLoRa::isNodeBusy(i)) {
                candidates.push_back(i);
            }
        }

        if (candidates.empty()) {
            return -1;
        }

        int idx = getRandomValue(0, candidates.size() - 1);
        return candidates[idx];
    }

    void init() {
        if (initialized) return;
        initialized = true;
        schedules.clear();
        Serial.println("[Scheduler] Module initialized. Auto-starting default schedules (BIRDS + PRANK)...");
        createBirdsSchedule();
        createPrankSchedule();
    }

    void stopAllSchedules() {
        for (auto& sched : schedules) {
            sched.enabled = false;
        }
        Serial.println("[Scheduler] All schedules stopped.");
    }

    bool isRunning() {
        for (const auto& sched : schedules) {
            if (sched.enabled) return true;
        }
        return false;
    }

    bool setSchedule(const ScheduleConfig& config) {
        init();
        for (auto& sched : schedules) {
            if (String(sched.name).equalsIgnoreCase(config.name)) {
                sched = config;
                sched.nextTriggerMs = millis() + 1000; // Trigger first sound 1 second from now for immediate auto-play
                Serial.printf("[Scheduler] Updated schedule '%s' (Folder: %s, Period: %u-%us, Vol: %u-%u%%)\n",
                              sched.name, sched.folder, sched.periodMinSec, sched.periodMaxSec,
                              sched.volumeMinPct, sched.volumeMaxPct);
                return true;
            }
        }

        ScheduleConfig newSched = config;
        newSched.nextTriggerMs = millis() + 1000; // Trigger first sound 1 second from now for immediate auto-play
        schedules.push_back(newSched);
        Serial.printf("[Scheduler] Added schedule '%s' (Folder: %s, Period: %u-%us, Vol: %u-%u%%)\n",
                      newSched.name, newSched.folder, newSched.periodMinSec, newSched.periodMaxSec,
                      newSched.volumeMinPct, newSched.volumeMaxPct);
        return true;
    }

    bool removeSchedule(const String& name) {
        for (auto it = schedules.begin(); it != schedules.end(); ++it) {
            if (String(it->name).equalsIgnoreCase(name)) {
                Serial.printf("[Scheduler] Removed schedule '%s'\n", it->name);
                schedules.erase(it);
                return true;
            }
        }
        return false;
    }

    // =========================================================================
    //  SCHEDULE DEFINITION FUNCTIONS & TEMPLATES
    //  -----------------------------------------------------------------------
    //  To create a new schedule:
    //    1. Copy the template function below (or an existing schedule function).
    //    2. Adjust folder name, period (seconds), volume (%), and target mode.
    //    3. Call setSchedule(config) at the end of your function.
    //    4. Add a preset trigger for it inside startPreset().
    // =========================================================================

    /* 
    // ------------------- COPY-PASTE TEMPLATE FOR NEW SCHEDULE -------------------
    void createCustomSchedule() {
        ScheduleConfig config;
        
        // 1. Identifier & Folder Name
        strncpy(config.name, "MY_SCHED", sizeof(config.name) - 1);       // Short name for console logging
        strncpy(config.folder, "MY_FOLDER", sizeof(config.folder) - 1);   // Category folder on LittleFS/PSRAM

        // 2. Active Toggle State
        config.enabled = true;

        // 3. Interval Bounds (Random period in seconds between audio triggers)
        config.periodMinSec = 10;                                          // Min interval (seconds)
        config.periodMaxSec = 30;                                          // Max interval (seconds)

        // 4. Volume Bounds (Random volume % per trigger event)
        config.volumeMinPct = 40;                                          // Min volume (0 - 100%)
        config.volumeMaxPct = 80;                                          // Max volume (0 - 100%)

        // 5. Target Allocation Mode
        //    • TARGET_RANDOM_NODE  : Picks any online & non-busy node (Master Node A or Slaves B-E)
        //    • TARGET_RANDOM_SLAVE : Picks any online & non-busy Slave node (Slaves B-E only)
        //    • TARGET_BROADCAST    : Broadcasts to ALL nodes simultaneously if none are busy
        //    • TARGET_SPECIFIC     : Targets a specific node ID (0 to 4)
        config.targetMode = TARGET_RANDOM_NODE;
        config.specificNodeId = 0;                                         // Target Node ID if TARGET_SPECIFIC

        // 6. Register Schedule
        setSchedule(config);
    }
    */

    // --- 1. BIRDS SCHEDULE ---
    // Plays random bird chirps from folder /BIRDS every 5 to 20 seconds at 30-80% volume
    void createBirdsHighSchedule() {
        ScheduleConfig birds;
        strncpy(birds.name, "BIRDS_HIGH", sizeof(birds.name) - 1);
        strncpy(birds.folder, "BIRDS", sizeof(birds.folder) - 1);
        birds.enabled = true;
        birds.periodMinSec = 5;
        birds.periodMaxSec = 20;
        birds.volumeMinPct = 30;
        birds.volumeMaxPct = 70;
        birds.targetMode = TARGET_RANDOM_NODE;
        birds.specificNodeId = 0;
        setSchedule(birds);
    }

    // --- 2. PRANK SCHEDULE ---
    // Plays surprise sounds from folder /PRANK every 15 to 45 seconds at 40-90% volume
    void createPrankLowSchedule() {
        ScheduleConfig prank;
        strncpy(prank.name, "PRANK_LOW", sizeof(prank.name) - 1);
        strncpy(prank.folder, "PRANK", sizeof(prank.folder) - 1);
        prank.enabled = true;
        prank.periodMinSec = 60*1;  // x minutes
        prank.periodMaxSec = 60*2;  // y minutes 
        prank.volumeMinPct = 30;
        prank.volumeMaxPct = 50;
        prank.targetMode = TARGET_RANDOM_NODE;
        prank.specificNodeId = 0;
        setSchedule(prank);
    }

    void createBirdsSchedule() {
        createBirdsHighSchedule();
    }

    void createPrankSchedule() {
        createPrankLowSchedule();
    }

    // --- 3. MUSIC SCHEDULE ---
    // Plays surprise sounds from folder /MUSIC every 15 to 45 seconds at 40-90% volume
    void createMusicSchedule() {
        #if 0
        ScheduleConfig music;
        strncpy(music.name, "MUSIC", sizeof(music.name) - 1);
        strncpy(music.folder, "MUSIC", sizeof(music.folder) - 1);
        music.enabled = true;
        music.periodMinSec = 60*5;  // x minutes
        music.periodMaxSec = 60*7;  // y minutes 
        music.volumeMinPct = 60;
        music.volumeMaxPct = 75;
        music.targetMode = TARGET_RANDOM_NODE;
        music.specificNodeId = 0;
        setSchedule(music);
        #endif
    }

    // --- 3. MIXED MULTI-SCHEDULE (BIRDS + PRANK) ---
    // Runs 2 concurrent schedules: frequent bird chirps + occasional prank clips
    void createMixSchedule() {
        // Layer 1: Frequent background birds (period 5-15s, volume 30-70%)
        ScheduleConfig birds;
        strncpy(birds.name, "BIRDS_HIGH", sizeof(birds.name) - 1);
        strncpy(birds.folder, "BIRDS", sizeof(birds.folder) - 1);
        birds.enabled = true;
        birds.periodMinSec = 5;
        birds.periodMaxSec = 15;
        birds.volumeMinPct = 30;
        birds.volumeMaxPct = 70;
        birds.targetMode = TARGET_RANDOM_NODE;
        birds.specificNodeId = 0;
        setSchedule(birds);

        // Layer 2: Occasional prank overlay (period 30-90s, volume 50-90%)
        ScheduleConfig prank;
        strncpy(prank.name, "PRANK_LOW", sizeof(prank.name) - 1);
        strncpy(prank.folder, "PRANK", sizeof(prank.folder) - 1);
        prank.enabled = true;
        prank.periodMinSec = 30;
        prank.periodMaxSec = 90;
        prank.volumeMinPct = 50;
        prank.volumeMaxPct = 90;
        prank.targetMode = TARGET_RANDOM_NODE;
        prank.specificNodeId = 0;
        setSchedule(prank);
    }

    // --- 4. SPOOKY SCHEDULE ---
    // Plays scary/ambient sounds from folder /SPOOKY every 10 to 30 seconds at 40-85% volume
    void createSpookySchedule() {
        ScheduleConfig spooky;
        strncpy(spooky.name, "SPOOKY", sizeof(spooky.name) - 1);
        strncpy(spooky.folder, "SPOOKY", sizeof(spooky.folder) - 1);
        spooky.enabled = true;
        spooky.periodMinSec = 10;
        spooky.periodMaxSec = 30;
        spooky.volumeMinPct = 40;
        spooky.volumeMaxPct = 85;
        spooky.targetMode = TARGET_RANDOM_NODE;
        spooky.specificNodeId = 0;
        setSchedule(spooky);
    }

    // --- PRESET ACTIVATOR ---
    bool startPreset(const String& presetName) {
        init();
        String p = presetName;
        p.toLowerCase();
        p.trim();

        if (p == "off" || p == "stop") {
            stopAllSchedules();
            return true;
        }

        if (p == "birds" || p == "bird") {
            stopAllSchedules();
            createBirdsSchedule();
            return true;
        }

        if (p == "prank") {
            stopAllSchedules();
            createPrankSchedule();
            return true;
        }

        if (p == "mix" || p == "birds_prank") {
            stopAllSchedules();
            createBirdsSchedule();
            createPrankSchedule();
            return true;
        }

        if (p == "spooky") {
            stopAllSchedules();
            createSpookySchedule();
            return true;
        }

        Serial.printf("[Scheduler] Unknown preset: '%s'. Available: birds, prank, mix, spooky, off\n", presetName.c_str());
        return false;
    }

    void update() {
        if (NODE_ID != 0) return; // Only Master node executes scheduling logic
        if (schedules.empty()) return;

        uint32_t now = millis();

        for (auto& sched : schedules) {
            if (!sched.enabled) continue;

            if (now >= sched.nextTriggerMs) {
                // 1. Select random file from target folder
                String filename = getRandomFileFromFolder(sched.folder);
                if (filename.length() == 0) {
                    filename = getRandomNonSystemFile();
                }

                if (filename.length() == 0) {
                    // No audio file found; defer schedule by 10 seconds
                    sched.nextTriggerMs = now + 10000;
                    continue;
                }

                // 2. Find eligible non-busy node
                int targetNode = selectEligibleNode(sched.targetMode, sched.specificNodeId);
                if (targetNode < 0) {
                    // All candidate nodes are busy; defer trigger by 1-3 seconds
                    sched.nextTriggerMs = now + getRandomValue(1000, 3000);
                    continue;
                }

                // 3. Randomize volume
                uint8_t volPct = (uint8_t)getRandomValue(sched.volumeMinPct, sched.volumeMaxPct);

                // 4. Calculate next schedule period
                uint32_t nextSec = getRandomValue(sched.periodMinSec, sched.periodMaxSec);
                sched.nextTriggerMs = now + (nextSec * 1000);

                // 5. Dispatch trigger
                uint8_t target_id = (targetNode == 0xFF) ? 0xFF : (uint8_t)targetNode;
                
                // Scale volume per node config (Applying permanent 20% lower volume offset for Node B)
                if (target_id == 0xFF) {
                    for (int i = 0; i < 5; i++) {
                        float v = (float)volPct / 100.0f;
                        if (i == 1) v *= 0.80f; // Node B permanent -20% offset (single 4 Ohm speaker driver)
                        targetNodeConfigs[i].setVolume(v);
                    }
                    setTargetVolume_pct(volPct);
                } else {
                    float v = (float)volPct / 100.0f;
                    if (target_id == 1) v *= 0.80f; // Node B permanent -20% offset (single 4 Ohm speaker driver)
                    targetNodeConfigs[target_id].setVolume(v);
                    if (target_id == 0) {
                        setTargetVolume_pct(volPct);
                    }
                }

                Serial.printf("[Scheduler] Triggered '%s' (File: %s) -> Target: Node %s (Vol: %u%%). Next in %u s\n",
                              sched.name, filename.c_str(),
                              (target_id == 0xFF) ? "ALL" : String(target_id).c_str(),
                              volPct, nextSec);

                TimeSyncLoRa::broadcastPlayTrigger(filename.c_str(), targetPlaybackDelay_ms, targetNodeConfigs, target_id);
            }
        }
    }

    void printStatus() {
        Serial.println("\n=========================================");
        Serial.println("           SCHEDULER MODULE STATUS       ");
        Serial.println("=========================================");
        
        if (schedules.empty()) {
            Serial.println(" No schedules configured.");
        } else {
            uint32_t now = millis();
            for (const auto& sched : schedules) {
                int32_t secRemaining = (sched.nextTriggerMs > now) ? ((sched.nextTriggerMs - now) / 1000) : 0;
                Serial.printf(" • [%s] Folder: %-8s | Enabled: %-3s | Period: %2u-%2us | Vol: %2u-%2u%% | Next: in %d s\n",
                              sched.name, sched.folder, sched.enabled ? "YES" : "NO",
                              sched.periodMinSec, sched.periodMaxSec,
                              sched.volumeMinPct, sched.volumeMaxPct,
                              secRemaining);
            }
        }

        Serial.println("-----------------------------------------");
        Serial.println(" NODE AVAILABILITY MATRIX (Master View):");
        for (int i = 0; i < 5; i++) {
            char letter = 'A' + i;
            bool online = TimeSyncLoRa::isNodeOnline(i);
            bool busy = TimeSyncLoRa::isNodeBusy(i);
            Serial.printf("   Node %c (ID %d): %-7s | State: %s\n",
                          letter, i,
                          online ? "ONLINE" : "OFFLINE",
                          busy ? "BUSY (Playing)" : "IDLE (Free)");
        }
        Serial.println("=========================================\n");
    }

} // namespace Scheduler
