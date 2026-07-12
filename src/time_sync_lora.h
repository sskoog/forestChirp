#ifndef TIME_SYNC_LORA_H
#define TIME_SYNC_LORA_H

#include <Arduino.h>

extern volatile int loraSpiActiveCount;

namespace TimeSyncLoRa {

    // Packet type enum for custom sync protocol
    enum class PacketType : uint8_t {
        SYNC_REQUEST = 0x01,
        SYNC_RESPONSE = 0x02,
        PLAY_TRIGGER = 0x03,
        NODE_A_DATA = 0x04,
        WARM_UP = 0x05
    };

    // Power-saving state machine states
    enum class SystemState : uint8_t {
        IDLE = 1,      // Low-power duty cycle RX (sleep 500ms / listen 20ms)
        STANDBY = 2,   // Active low-latency continuous RX, active NTP sync requests
        PLAY = 3       // Audio playback ongoing (NTP requests paused to avoid I2S jitter)
    };

    extern volatile SystemState systemState;
    void setSystemState(SystemState state);
    const char* systemStateToString(SystemState state);

    // Node Configuration parameters for spatial rendering
    struct __attribute__((packed)) NodeConfig {
        int16_t dqs_degrees;    // DQS phase shift or rotation in degrees (0 - 360)
        int16_t dfs_freq_mHz;   // DFS frequency shift in milli-Hertz (0 - 2000)
    };

    struct __attribute__((packed)) SyncPacket {
        PacketType type;
        uint32_t seq;
        uint32_t t0;        // Client Tx Send Time
        uint32_t t1;        // Master Rx Receive Time
        uint32_t t2;        // Master Tx Reply Time
        uint32_t playTime;  // Master Playback Execution Time (for triggers)
        char filename[32];  // MP3 filename to play
        float volume;       // Target playback volume gain
        NodeConfig nodeConfigs[5]; // Spatial configurations for nodes A to E
    };

    // Node A Custom Data Packet struct
    struct __attribute__((packed)) NodeADataPacket {
        PacketType type;      // Packet Type (0x04 = NODE_A_DATA)
        uint32_t seq;         // Sequence number
        uint32_t timestamp;   // Master clock timestamp (millis)
        uint16_t pot1;        // Potentiometer 1 value (scaled 0 - 65535)
        uint16_t pot2;        // Potentiometer 2 value (scaled 0 - 65535)
        uint8_t buttonState;  // Button state (0 = pressed, 1 = released)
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

    // Module Lifecycle & Operations
    bool init(bool isMaster);
    void update();
    
    // Time & Synchronization Status
    uint32_t getMasterTime();
    bool isSynced();
    bool checkHardwareConnection();
    int32_t getClockOffset();
    uint32_t getTimeSinceLastSyncMs();
 
    // Playback Coordination and Data Broadcast
    void broadcastPlayTrigger(const char* filename, uint32_t delayMs, const NodeConfig* nodeConfigs);
    bool checkPlayTrigger(char* filenameOut, uint32_t& triggerTimeOut);
    void sendNodeAData(uint8_t buttonState);
    void sleep();

} // namespace TimeSyncLoRa

#endif // TIME_SYNC_LORA_H
