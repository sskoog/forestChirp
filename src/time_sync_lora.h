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
        NODE_A_DATA = 0x04
    };

    // Node Configuration parameters for spatial rendering
    struct __attribute__((packed)) NodeConfig {
        int16_t dqs_degrees;  // DQS rotation (0 - 360)
        int16_t dfs_freq_mH;   // DFS frequency shift in mH (+/-)
    };

    // Protocol packet payload struct
    struct __attribute__((packed)) SyncPacket {
        PacketType type;
        uint32_t seq;
        uint32_t t0;        // Client Tx Send Time
        uint32_t t1;        // Master Rx Receive Time
        uint32_t t2;        // Master Tx Reply Time
        uint32_t playTime;  // Master Playback Execution Time (for triggers)
        char filename[32];  // MP3 filename to play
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
