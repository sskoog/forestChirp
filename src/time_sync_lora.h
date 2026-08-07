#ifndef TIME_SYNC_LORA_H
#define TIME_SYNC_LORA_H

#include <Arduino.h>

#include <freertos/semphr.h>
extern volatile int loraSpiActiveCount;
#if (DISABLE_SD_CARD == 0)
extern SemaphoreHandle_t spiMutex;
#endif

namespace TimeSyncLoRa {

    // Packet type enum for custom sync protocol
    enum class PacketType : uint8_t {
        SYNC_REQUEST = 0x01,
        SYNC_RESPONSE = 0x02,
        PLAY_TRIGGER = 0x03,
        NODE_A_DATA = 0x04,
        WAKE_UP = 0x05,
        SYNC_BEACON = 0x06
    };

    // Power-saving state machine states
    enum class SystemState : uint8_t {
        IDLE = 1,      // Low-power duty cycle RX (sleep 500ms / listen 20ms)
        STANDBY = 2,   // Active low-latency continuous RX, active NTP sync requests
        PLAY = 3       // Audio playback ongoing (NTP requests paused to avoid I2S jitter)
    };

    extern volatile SystemState systemState;
    void setSystemState(SystemState state, bool force = false);
    const char* systemStateToString(SystemState state);

    // Node Configuration parameters for spatial rendering
    struct __attribute__((packed)) NodeConfig {
        uint8_t volume_gain;    // 0 = mute, 255 = 1.0f max gain (scaled linearly)
        uint8_t dqs_phase;      // 0 - 255 maps to 0 - 360 degrees
        uint8_t dfs_freq;       // 0 - 255 maps to 0 - 2048 mHz (1 unit = 8 mHz)
        uint8_t dsp_mode;       // DSP mode (0 to 4)

        void setVolume(float vol);
        float getVolume() const;

        void setDqsDegrees(int16_t deg);
        int16_t getDqsDegrees() const;

        void setDfsFreqMhz(int16_t mHz);
        int16_t getDfsFreqMhz() const;
    };

    struct __attribute__((packed)) SyncRequestPacket {
        PacketType type;      // SYNC_REQUEST
        uint8_t node_id;      // Sender Node ID
        uint8_t vBat;         // Battery voltage scaled (V*10)
        uint32_t seq;
        uint32_t t0;          // Client Tx Send Time
    };

    struct __attribute__((packed)) SyncResponsePacket {
        PacketType type;      // SYNC_RESPONSE
        uint32_t seq;
        uint32_t t0;          // Client Tx Send Time
        uint32_t t1;          // Master Rx Receive Time
        uint32_t t2;          // Master Tx Reply Time
    };

    struct __attribute__((packed)) PlayTriggerPacket {
        PacketType type;      // PLAY_TRIGGER
        uint8_t target_node_id; // 0xFF = Broadcast, 0-4 = specific Node ID index (0=A, 1=B, etc.)
        uint32_t playTime;  // Master Playback Execution Time (for triggers)
        char filename[32];  // MP3 filename to play
        NodeConfig nodeConfigs[4]; // Spatial configurations for nodes B to E
    };

    struct __attribute__((packed)) WakeUpPacket {
        PacketType type;      // WAKE_UP
        uint8_t target_node_id; // 0xFF = Broadcast, 0-4 = specific Node ID index
    };

    // Node A Custom Data Packet struct
    struct __attribute__((packed)) NodeADataPacket {
        PacketType type;      // Packet Type (0x04 = NODE_A_DATA)
        uint32_t seq;         // Sequence number
        uint32_t timestamp;   // Master clock timestamp (millis)
        uint16_t pot2;        // Potentiometer 2 value (scaled 0 - 65535)
        uint8_t buttonState;  // Button state (0 = pressed, 1 = released)
    };

    struct __attribute__((packed)) SyncBeaconPacket {
        PacketType type;      // SYNC_BEACON = 0x06
        uint8_t volume_gain;  // Master's current volume gain (0-255)
        uint8_t dsp_mode;     // Master's current DSP mode (0-4)
        uint16_t seq;         // Sequence number
        uint64_t t_master;    // Master's microsecond clock (esp_timer_get_time) at Tx trigger
    };



    // radioMode state representations:
    //  0 = Disabled / Off
    // -1 = SX1262 SPI error
    // -2 = SX1262 not present (hardware not connected)
    //  1 = IDLE (Maps to SX1262 STDBY_RC or STDBY_XOSC hardware states)
    //  2 = TX (Maps to SX1262 TX hardware state during packet transmission)
    //  3 = RX (Maps to SX1262 RX hardware state. SX1262 can operate in:
    //         - Continuous RX: Master constantly listens on the carrier.
    //         - Duty Cycled RX: Follower oscillates between listening and sleeping to conserve power.)
    //  4 = SLEEP (Maps to SX1262 SLEEP low-power mode)
    extern volatile int radioMode;
    extern volatile bool pendingSyncOkSound;
    extern volatile bool pendingRadioFailedSleep;

    struct SlaveTracker {
        uint8_t nodeId;             // Node ID (1 to 4 for Slaves B to E)
        bool online;                // True if last contact was recent
        uint32_t lastSeenTimestamp; // Millis of last received packet
        uint32_t lastSentTimestamp; // Millis of last transmitted packet
        NodeConfig config;          // Current spatial configuration
        uint8_t vBat;               // Battery voltage scaled (V*10)
        bool isPlaying;             // Reported playing state
        uint32_t busyUntilMs;       // Estimated busy end timestamp (millis)
    };

    extern SlaveTracker slaveTrackers[4];
    void printSlaveStatusTable();

    // Node Availability Helpers
    bool isNodeOnline(uint8_t nodeId);
    bool isNodeBusy(uint8_t nodeId);
    void markNodeBusy(uint8_t nodeId, uint32_t durationMs);

    // Module Lifecycle & Operations
    bool init(bool isMaster);
    void update();
    
    // Time & Synchronization Status
    uint32_t getMasterTime();
    bool isSynced();
    bool checkHardwareConnection();
    int32_t getClockOffset();
    uint32_t getTimeSinceLastSyncMs();
    uint32_t getMsUntilNextSync();
 
    // Playback Coordination and Data Broadcast
    void broadcastPlayTrigger(const char* filename, uint32_t delayMs, const NodeConfig* nodeConfigs, uint8_t target_node_id = 0xFF);
    void broadcastSyncBeacon();
    bool checkPlayTrigger(char* filenameOut, uint32_t& triggerTimeOut);
    bool hasPendingTrigger();
    void sendNodeAData(uint8_t buttonState);
    void sleep();
    void wakeup();

} // namespace TimeSyncLoRa

#endif // TIME_SYNC_LORA_H
