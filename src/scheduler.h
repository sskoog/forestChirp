#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <Arduino.h>
#include <vector>

namespace Scheduler {

    // Target allocation modes for scheduled playback events
    enum TargetMode : uint8_t {
        TARGET_RANDOM_NODE = 0,   // Random online & non-busy node (Master Node A or Slaves B-E)
        TARGET_RANDOM_SLAVE = 1,  // Random online & non-busy Slave node (Slaves B-E only)
        TARGET_BROADCAST = 2,     // Broadcast to all nodes (0xFF) if none are busy
        TARGET_SPECIFIC = 3       // Target specific node ID (0-4)
    };

    // Configuration structure for an individual audio playback schedule
    struct ScheduleConfig {
        char name[16];           // Short schedule identifier e.g. "BIRDS", "PRANK"
        char folder[32];         // Target category/folder name e.g. "BIRDS", "PRANK"
        bool enabled;            // Active status flag
        uint32_t periodMinSec;   // Minimum period between triggers (seconds)
        uint32_t periodMaxSec;   // Maximum period between triggers (seconds)
        uint8_t volumeMinPct;    // Minimum target volume percentage (0-100%)
        uint8_t volumeMaxPct;    // Maximum target volume percentage (0-100%)
        TargetMode targetMode;   // Target node selection strategy
        uint8_t specificNodeId;  // Target node ID if targetMode == TARGET_SPECIFIC

        // Internal runtime tracking
        uint32_t nextTriggerMs;  // Millisecond timestamp for next scheduled trigger
    };

    // Initialize the scheduler module
    void init();

    // Periodic update function to be called from loop() on Master
    void update();

    // Start a pre-configured schedule profile ("birds", "prank", "mix", "spooky", "off")
    bool startPreset(const String& presetName);

    // Stop and disable all active schedules
    void stopAllSchedules();

    // Add or update a schedule configuration
    bool setSchedule(const ScheduleConfig& config);

    // Remove a schedule by name
    bool removeSchedule(const String& name);

    // Print active schedules and node busy status table to Serial console
    void printStatus();

    // Returns true if at least one schedule is actively running
    bool isRunning();

    // Schedule Definition / Preset Builder Functions
    void createBirdsSchedule();
    void createBirdsHighSchedule();
    void createPrankSchedule();
    void createPrankLowSchedule();
    void createMixSchedule();
    void createSpookySchedule();

} // namespace Scheduler

#endif // SCHEDULER_H
