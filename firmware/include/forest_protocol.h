#ifndef FOREST_PROTOCOL_H
#define FOREST_PROTOCOL_H

#include <Arduino.h>
// LoRa RF Configurations
#define LORA_FREQ         868.0
#define LORA_BW           125.0
#define LORA_SF           9
#define LORA_CR           7
#define LORA_SYNC_WORD    0x7A // Custom Sync Word to isolate from other networks
#define LORA_POWER        22
#define LORA_PREAMBLE     8

// Command Types
#define CMD_PLAY_SCHEDULE 0x01
#define CMD_ENTER_OTA     0x02

// Max events per packet to keep LoRa time-on-air very low
#define MAX_EVENTS_PER_PACKET 5

// Node IDs
#define NODE_ID_BROADCAST 0 // Target all nodes

struct PlayEvent {
    uint8_t  target_node_id; // 0 for broadcast, 1-5 for specific node
    uint16_t sound_id;       // Maps to "0000.mp3" -> "xxxx.mp3"
    uint32_t play_time;      // Absolute RTC time (in ms or epoch) to trigger sound
    uint8_t  audio_volume;   // Software volume gain/attenuation (0 = mute, 255 = 0dB/max, steps of 0.2dB)
} __attribute__((packed));

struct LoRaPacket {
    uint32_t master_timestamp; // Current time of Master (for clock synchronization)
    uint8_t  command_type;     // Type of command (e.g. CMD_PLAY_SCHEDULE)
    uint8_t  event_count;      // How many events are in the payload (0 to MAX_EVENTS_PER_PACKET)
    PlayEvent events[MAX_EVENTS_PER_PACKET];
} __attribute__((packed));

#endif // FOREST_PROTOCOL_H
