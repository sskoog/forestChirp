# Master-Initiated LoRa Time Synchronization & Control Protocol
**Hardware:** ESP32-S3 & Semtech SX1262 (Seeed Studio XIAO ESP32S3)  
**Objective:** Master-initiated, sub-10 ms time synchronization across a distributed outdoor node network while minimizing follower battery consumption and supporting real-time volume & DSP mode control propagation.

---

## 1. Architectural Overview: Master-Initiated Synchronous Beacons
Standard LoRa networks operate asynchronously (ALOHA). Shifting to a master-initiated architecture removes slave-side polling contention and provides predictable, power-efficient synchronization.

* **Master Node (Node A / ID 0):** Maintains high-resolution microsecond master timeline (`esp_timer_get_time()`). Broadcasts periodic `SYNC_BEACON` packets (every 10 seconds) and triggers immediate beacons upon configuration changes.
* **Follower Nodes (Nodes B–E / IDs 1–4):** Oscillate between low-power duty-cycled listening (IDLE state) and continuous RX (STANDBY state). Follower local clocks are locked to the Master timeline using time-stamped beacon arrivals.

---

## 2. Sleep & Duty Cycle Management
To maintain sub-10 ms precision while minimizing power drain:

* **IDLE State (Duty-Cycled RX):** Followers listen for 20 ms every 500 ms. SX1262 operates in Duty-Cycled RX mode, dropping average system current.
* **STANDBY / PLAY State:** When active synchronization or audio playback is required, followers enter STANDBY or PLAY states (continuous RX at 160 MHz CPU) to achieve sub-millisecond LoRa packet reception latency.
* **Fast Wake-Up Sequence:** To wake followers out of IDLE sleep before initiating playback, the Master sends a burst of 3 back-to-back `WAKE_UP` packets (`0x05`) with long preambles (100 ms spacing), followed immediately (50 ms) by a `SYNC_BEACON` (`0x06`). Followers lock clock synchronization within <450 ms (guaranteed within a 1.0-second timeout window).

---

## 3. Protocol Packet Structures

### 3.1. Sync Beacon Packet (`SYNC_BEACON` = 0x06) — 13 Bytes
Broadcasted periodically by the Master every 10 seconds, or immediately upon serial CLI volume/DSP mode adjustments:

```cpp
struct __attribute__((packed)) SyncBeaconPacket {
    PacketType type;      // 0x06 (SYNC_BEACON)
    uint8_t volume_gain;  // Master current target volume gain (0 to 255)
    uint8_t dsp_mode;     // Master active DSP mode (0 to 4)
    uint16_t seq;         // Sequence counter
    uint64_t t_master;    // Master microsecond uptime clock at Tx trigger
};
```

### 3.2. Play Trigger Packet (`PLAY_TRIGGER` = 0x03) — 54 Bytes
Broadcasted by the Master to schedule synchronized playback across target follower nodes:

```cpp
struct __attribute__((packed)) NodeConfig {
    uint8_t volume_gain;  // Target playback volume gain (0-255)
    uint8_t dqs_phase;    // Spatial delay phase rotation angle (0-255 -> 0-360°)
    uint8_t dfs_freq;     // Frequency shift index (0-255 -> 0-2048 mHz)
    uint8_t dsp_mode;     // Target DSP mode (0-4)
};

struct __attribute__((packed)) PlayTriggerPacket {
    PacketType type;          // 0x03 (PLAY_TRIGGER)
    uint8_t target_node_id;   // 0xFF = Broadcast, 1-4 = Target follower node
    uint32_t playTime;        // Master execution timestamp for playback start
    char filename[32];        // Null-terminated MP3 path (e.g. "/MUSIC/Tenderness.mp3")
    NodeConfig nodeConfigs[4];// Spatial configurations for nodes B, C, D, E
};
```

### 3.3. Wake-Up Packet (`WAKE_UP` = 0x05) — 2 Bytes
Broadcasted by the Master to wake duty-cycling follower nodes:

```cpp
struct __attribute__((packed)) WakeUpPacket {
    PacketType type;        // 0x05 (WAKE_UP)
    uint8_t target_node_id; // 0xFF = Broadcast, 1-4 = Specific follower ID
};
```

---

## 4. Time-on-Air (ToA) & Offset Compensation
When a follower receives a `SYNC_BEACON` packet, the hardware interrupt (`DIO1` pin mapped to `IRAM_ATTR` ISR) captures the local microsecond timestamp $T_{\text{Slave\_Rx}}$.

The local clock offset $\Delta$ is computed as:
$$\Delta = (T_{\text{Master}} + T_{\text{ToA}}) - T_{\text{Slave\_Rx}}$$

Where $T_{\text{ToA}}$ is the physical Time-on-Air of the 13-byte beacon packet (at SF7, 125 kHz BW, CR 4/5, $T_{\text{ToA}} \approx 31.04\text{ ms}$).

---

## 5. Dynamic Real-Time Parameter Propagation

During active playback or standby operation, changes made on the Master node are immediately propagated across the network:

1. **Volume Updates (`v <pct>`):** Changing volume on Master updates `volume_gain` and immediately triggers `TimeSyncLoRa::broadcastSyncBeacon()`. Followers parse `volume_gain` and scale their audio gain smoothly in real time.
2. **DSP Mode Updates (`m <mode>`):** Changing DSP mode (`0` to `4`) on Master updates `dsp_mode` and triggers `broadcastSyncBeacon()`. Followers parse `dsp_mode` and dynamically reconfigure their active DSP audio pipeline without interrupting playback.
3. **Single Radio Error Warning:** If a follower loses master sync after the 1.0-second timeout, a single warning (`radio_failed.mp3`) is played once per boot cycle to prevent repetitive audio loops.