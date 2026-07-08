#ifndef TIME_SYNC_LORA_H
#define TIME_SYNC_LORA_H

#include <Arduino.h>

namespace TimeSyncLoRa {

    // Packet type enum for custom sync protocol
    enum class PacketType : uint8_t {
        SYNC_REQUEST = 0x01,
        SYNC_RESPONSE = 0x02,
        PLAY_TRIGGER = 0x03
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
    };

    // Module Lifecycle & Operations
    bool init(bool isMaster);
    void update();
    
    // Time & Synchronization Status
    uint32_t getMasterTime();
    bool isSynced();
    bool checkHardwareConnection();
    int32_t getClockOffset();

    // Playback Coordination
    void broadcastPlayTrigger(const char* filename, uint32_t delayMs);
    bool checkPlayTrigger(char* filenameOut, uint32_t& triggerTimeOut);

} // namespace TimeSyncLoRa

#endif // TIME_SYNC_LORA_H
