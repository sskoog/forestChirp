# forestChirp Software Architecture & Communication Protocol

This document outlines the high-level software architecture, synchronization protocol, power-saving sleep strategy, and LoRa packet design for the **forestChirp** audio nodes.

---

## 1. Node Roles & Network Configuration

To simplify code maintenance, a single firmware image is deployed to all nodes. Each node identifies its role during booting:

*   **Node ID Configuration:**
    *   **Node 0:** Master Node (1 node)
    *   **Nodes 1 to 4:** Slave Nodes (4 nodes)
    *   *Implementation:* The Node ID is configured via a build flag in [firmware/main_all_nodes/platformio.ini](../firmware/main_all_nodes/platformio.ini) or read from a configuration file in the internal Flash memory (LittleFS).
*   **Behavioral Differences:**
    *   **Master Node (Node 0):** Manages the master clock, schedules chirping sequences, generates random seeds, and broadcasts synchronization beacons. It does not play audio itself (or it can, but its primary function is coordination).
    *   **Slave Nodes (Nodes 1–4):** Keep their local clocks synchronized to the Master's clock, listen for playback triggers, and execute timed audio playback.

---

## 2. Synchronization & Sequencer Protocol

To achieve a coordinated spatial "call-and-response" effect across multiple speakers situated tens of meters apart, the nodes must share a common timeline with sub-100 ms accuracy.

### A. Time Synchronization (Master-Initiated Beacon)
LoRa has noticeable transmission latency (10–30 ms depending on Spreading Factor and packet size). To achieve deterministic sub-10 ms synchronization across all nodes:
1.  The Master node periodically (every 10 seconds) broadcasts a `SYNC_BEACON` packet (`0x06`) containing its high-resolution microsecond clock (`esp_timer_get_time()`), sequence number, active target volume gain, and active DSP mode.
2.  Upon receiving the packet via hardware interrupt (`DIO1`), a follower node calculates its local clock offset ($\Delta$):
    ```
    Delta = (t_master + Time_On_Air) - t_slave_rx
    ```
3.  The follower locked virtual clock is maintained as:
    ```
    Virtual_Time = Slave_Local_Uptime_us + Delta
    ```
4.  **Real-Time Parameter Synchronization:** In addition to clock alignment, `SYNC_BEACON` packets instantly push Master CLI adjustments (volume percentage `v <pct>` and DSP mode `m <mode>`) to all follower nodes during active playback without interrupting audio decoding.

### B. Coordinated Playback (Call-and-Response)
Instead of starting playback immediately upon receiving a trigger (which would suffer from variable LoRa latency), all playbacks are scheduled in the future:

1.  **Trigger Message:** The Master broadcasts a `TRIGGER_SEQUENCE` message.
2.  **Target Time:** The message specifies a future target start time (e.g., `Target_Start_Time = Current_Virtual_Time + 500 ms`). This ensures all nodes receive and parse the packet well before the countdown finishes.
3.  **Relative Offsets:** The message contains a **Sequence ID** (referencing a pre-defined pattern) or a **Random Seed**.
4.  **Local Execution:** Each node reads the timeline of the selected sequence. For example:
    *   *Sequence 1 (Cuckoo Call-and-Response):*
        *   Node 1 plays `Gök/Gök-01.mp3` at `Target_Start_Time + 0 ms`
        *   Node 2 plays `Gök/Gök-02.mp3` at `Target_Start_Time + 1500 ms`
        *   Node 3 plays `Gök/Gök-01.mp3` at `Target_Start_Time + 3000 ms`
    *   Each node sets an internal timer and plays its assigned file when its specific time is reached.

### C. Seed-Based Randomized Playback (Bandwidth-Efficient Spatial Audio)
To create non-repeating, natural forest soundscapes without sending large audio playlists over the air:
1.  The Master broadcasts a `TRIGGER_RANDOM` command containing a 32-bit **Random Seed** and a **Folder ID** (e.g. `Bofink`, `Gök`, or `Melodies`).
2.  All nodes run the same pseudo-random number generator (PRNG) initialized with the **same seed**.
3.  Each node independently generates the exact same playback schedule:
    *   *Calculated schedule:* Node 2 plays file 3 at 200 ms; Node 1 plays file 1 at 1400 ms; Node 4 plays file 5 at 3100 ms.
4.  Each node executes only the events matching its own Node ID. This allows high-complexity spatial audio patterns using a single 8-byte LoRa command!

### D. Master Node Audio Scheduler Module
To automate dynamic, non-repeating spatial soundscapes across the forest array, the Master node implements a high-level **Audio Scheduler Module** (`src/scheduler.h`, `src/scheduler.cpp`).

1. **Folder/Category Based Selection:** Audio files are selected dynamically from specified filesystem folders (`BIRDS`, `PRANK`, `MUSIC`, `SPOOKY`) scanned into the global catalog during bootup.
2. **Parametric Randomization:** Each schedule defines:
   * **Period Bounds (`periodMinSec` – `periodMaxSec`):** Randomizes interval between triggers (e.g., 5 to 20 seconds).
   * **Volume Bounds (`volumeMinPct` – `volumeMaxPct`):** Randomizes output volume percentage per trigger (e.g., 30% to 80%).
   * **Target Allocation Mode:** `TARGET_RANDOM_NODE` (Master A or Slaves B–E), `TARGET_RANDOM_SLAVE` (Slaves B–E only), `TARGET_BROADCAST` (All nodes), or `TARGET_SPECIFIC`.
3. **Node Availability & Conflict Prevention:**
   * Before dispatching a trigger, the Master checks the node availability matrix (`TimeSyncLoRa::isNodeOnline(id)` and `TimeSyncLoRa::isNodeBusy(id)`).
   * Busy state is calculated using estimated MP3 file duration (`estimateAudioDurationMs()`) combined with slave heartbeat audio status reporting.
   * If candidate nodes are busy, the scheduler defers its trigger by a short random backoff (1–3 seconds) until a speaker finishes playing, **guaranteeing zero audio collisions on any single node**.
4. **Multi-Schedule Mixing:**
   * Multiple schedules can run concurrently (e.g. `mix` preset combining `BIRDS_HIGH` background chirps with `PRANK_LOW` occasional humor clips).
   * Schedules run independent timers while respecting shared node availability, creating a rich, multi-layered acoustic environment.
5. **Topology Adaptability:**
   * **No Slaves Online:** Master automatically plays scheduled sounds locally, acting as a standalone player.
   * **1 Slave Online:** Alternates / ping-pongs sounds between Master and the online Slave.
   * **All Slaves Online:** Distributes audio randomly across the full 5-speaker 3D spatial network.

---

## 3. Power Management & Sleep Strategy

Because the nodes are battery-powered, keeping the ESP32-S3 and LoRa modules active continuously will drain the batteries rapidly. 

*   **ESP32-S3 Active Current:** ~100 mA
*   **ESP32-S3 Deep Sleep Current:** ~10 uA
*   **TPA3118 Amp Standby (Muted) Current:** < 1 mA (using the SD/MUTE pin)

Two low-power strategies are viable for this hardware configuration:

---

### Strategy A: Slotted Time Synchronization Schedule (Duty Cycling)
The network operates on a synchronized schedule where both the microcontroller and radio go to sleep, waking up at pre-determined intervals:

```
|<----------------------- 5 Minute Total Cycle ----------------------->|
|-- 10 Sec Active Window --|----------------- 4 Min 50 Sec Sleep ----------------|
| Sync & Trigger Broadcast |               ESP32-S3 in Deep Sleep                |
| LoRa Rx Active           |               LoRa in Sleep Mode                    |
| Audio Playback           |               Amp Shutdown (SD/MUTE Low)            |
```

1.  **Awake Window (e.g., 10 seconds):**
    *   Every 5 minutes, all nodes wake up via internal RTC timers.
    *   Slaves open their LoRa receivers in continuous receive mode (`RX_CONTINUOUS`).
    *   The Master sends a `TIME_SYNC` packet and any `TRIGGER_SEQUENCE` packets.
    *   Nodes play sounds, muting/unmuting the amplifier before and after playback.
2.  **Sleep Period (e.g., 4 minutes 50 seconds):**
    *   The ESP32-S3 puts the SX1262 LoRa module into sleep mode.
    *   The ESP32-S3 pulls the TPA3118 Amp SD/MUTE pin LOW to shut down the amplifier.
    *   The ESP32-S3 enters Deep Sleep, configuring its internal RTC timer to wake up for the next slot.
3.  **Power Consumption & Battery Life:**
    *   Awake (10s): 100 mA
    *   Sleep (290s): 10 uA (ESP32) + 20 uA (LoRa sleep) + 1.0 mA (DC/DC buck converter quiescent current) ≈ 1.03 mA
    *   Average Current Consumption:
        ```
        I_avg = ((10s * 100mA) + (290s * 1.03mA)) / 300s ≈ 4.33 mA
        ```
    *   Runtime (3500 mAh battery): **~808 hours (33 days)** of continuous 24/7 operation.

---

### Strategy B: LoRa Wake-on-Radio (WOR) using SX1262 CAD / RxDutyCycle
In this strategy, the **ESP32-S3 enters Light-Sleep** to preserve its RAM state and eliminate bootup latency, while the **SX1262 LoRa chip remains partially active in a low-power listening state**. When a valid packet preamble is detected, the SX1262 triggers an interrupt to wake up the ESP32-S3.

#### 1. Hardware Compatibility & Sleep Wakeup
*   On the Seeed Studio XIAO ESP32-S3 with Wio-SX1262 kit, the **DIO1 interrupt pin** of the SX1262 is physically routed to **GPIO 39** (MTCK JTAG pad) of the ESP32-S3.
*   **GPIO 39 is not an RTC-capable pin**, meaning it cannot wake the ESP32-S3 from Deep Sleep. Therefore, the system utilizes **Light-Sleep** mode which keeps the RAM powered and allows wakeup from any digital GPIO.
*   *Implementation:* Wakeup on DIO1 going HIGH is configured using Espressif's GPIO wakeup APIs:
    ```cpp
    gpio_wakeup_enable((gpio_num_t)39, GPIO_INTR_HIGH_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    ```

#### 2. SX1262 Low-Power Listening Modes
Instead of keeping the SX1262 receiver on continuously (which draws ~4.5 mA), the SX1262 is configured in **Rx Duty Cycle / Channel Activity Detection (CAD)** mode:
*   The SX1262 sleeps for most of the cycle, waking up automatically every 200 ms to check the channel for a LoRa preamble (taking ~5 ms).
*   **Average SX1262 Current in WOR mode:** drops from 4.5 mA to **~0.3 mA**.
*   **Transmission Requirements:** To guarantee the sleeping Slaves detect the trigger, the Master must send a command packet with an **extended preamble** (at least 250 ms long) to bridge the 200 ms sleep gaps of the Slaves.
*   **Wake-up Event Flow:**
    1.  The Master transmits a packet with a long preamble.
    2.  The Slave SX1262 detects the preamble during a CAD check, receives the payload, and pulls its **DIO1 (GPIO 39)** line HIGH.
    3.  The ESP32-S3 wakes up immediately (within 1 ms) from Light-Sleep.
    4.  The ESP32-S3 resumes execution, reads the packet over SPI, unmutes the amplifier, plays the audio sequence, and then returns to Light-Sleep.

#### 3. Power Consumption & Battery Life:
*   Sleep State (Standby): ~15 mA (ESP32 light sleep) + 300 uA (SX1262 CAD duty cycle) + 1.0 mA (DC/DC buck converter quiescent current) ≈ 16.3 mA. (Note: Can be further reduced depending on configuration).
*   Average Current Consumption (assuming sporadic sound playbacks): **~16.4 mA**.
*   Runtime (3500 mAh battery): **~213 hours (~8.8 days)** of continuous 24/7 operation under Scenario B, or longer under low-duty cycle configurations.

---

### Comparison & Recommendation

| Criteria | Strategy A (Slotted Sync) | Strategy B (Wake-on-Radio / WOR) |
|---|---|---|
| **Average Sleep Current** | ~4.33 mA | **~16.4 mA** |
| **Battery Life (24/7)** | **~33 days** | ~8.8 days |
| **Latency** | Sleep interval (e.g. up to 5 min) | **Instant (< 250 ms)** |
| **Code Complexity** | High (requires clock-drift tracking) | **Low (no clock sync required)** |
| **Vulnerability** | Clock drift can cause missed windows | High-frequency noise or other LoRa nodes can trigger false wakeups |

---

### Strategy C: Dynamic CPU Clock Scaling (Dynamic Frequency Scaling / DFS)
Rather than putting the follower nodes into deep sleep or light sleep—which suspends native USB CDC virtual COM ports and disrupts active monitoring—followers can scale their CPU clock speed dynamically based on active state. Recent hardware integration testing uncovered critical hardware limitations that govern DFS on the ESP32-S3:

1.  **Native USB CDC Clocking Requirements:**
    *   **Limitation:** The ESP32-S3's internal hardware USB OTG/CDC controller (which exposes the virtual COM ports on the Seeed Studio board) requires a fixed **48 MHz clock** derived from the system PLL to maintain connection integrity with the host PC.
    *   **Resolution (`SystemState::STANDBY` = 80 MHz):** Setting the standby clock speed to **80 MHz** (`CPU_FCK_MED`) keeps the system PLL active enough to synthesize the mandatory 48 MHz USB PHY clock, keeping debug logging active while still reducing baseline active power draw by **~65%** (down to ~15 mA).
    *   **Resolution (`SystemState::IDLE` = 20 MHz):** When the follower nodes transition into their low-power `IDLE` state (no active monitoring needed in the forest), the CPU drops to **20 MHz** (`CPU_FCK_LOW`) and disables the internal PLL, running directly from the external crystal (XTAL) clock to drop core current to ~6 mA. This disables the native USB virtual COM port but maximizes energy savings.

2.  **Octal PSRAM Controller (MSPI) Clock Alignment & Bypass:**
    *   **Limitation:** The Seeed Studio XIAO ESP32-S3 includes high-speed **Octal PSRAM** running at 80 MHz, mapped directly via the MSPI (Memories SPI) controller. Shifting CPU frequencies on-the-fly (e.g., from 240 MHz to 160 MHz) shifts MSPI dividers, which corrupts PSRAM memory-mapped buffers and crashes the Helix MP3 decoder.
    *   **Resolution (`DISABLE_PSRAM` = 1):** To run at optimized low-power frequencies (160 MHz during playback), the Octal PSRAM functions are completely bypassed. All audio buffers and Helix MP3 decoder operations are allocated in the fast internal SRAM. This ensures complete clock stability and allows the CPU to run safely at **160 MHz** during active playback (`PLAY`).

3.  **Redundant Clock Switch & SPI Protection:**
    *   **Limitation:** Halting the CPU clock to reconfigure PLL dividers during active SPI or LoRa transactions corrupts peripheral registers.
    *   **Resolution:** The state machine checks the current clock frequency via `getCpuFrequencyMhz()` and only performs a clock switch when transitioning between states, preventing redundant divider calculations. Frequency shifts are guarded to prevent register corruption. A `delay(1)` rate-limiter is added at the end of the main `loop()` to limit hot-loop spinning to 1000 Hz, reducing idle CPU core load from 100% to under 1%.

**Recommendation:**
*   **Strategy B (Wake-on-Radio / Light Sleep)** is recommended for production deployments where absolute maximum battery life is required.
*   **Strategy C (Dynamic CPU Clock Scaling)** is implemented universally across all nodes for development and telemetry testing, enabling significant power savings while keeping the serial debugging consoles fully active and readable during active standby.

*Note: To prevent multi-core heap corruption, followers defer audio triggers received in the background LoRa task (Core 0) using a thread-safe flag, executing `playSound()` safely in the main loop context (Core 1).*

---

### 3.2.1 Implemented Hybrid Low-Power State Machine (IDLE / STANDBY / PLAY)

To avoid the ~1 second bootup latency and memory wipes associated with raw Deep Sleep (which would break real-time, low-latency audio triggers), the system implements a hybrid low-power state machine:

1. **`IDLE` (Low Power Mode):**
   - The CPU frequency scales down to **20 MHz** (disabling the internal PLL and native USB CDC).
   - The SX1262 LoRa module is placed in an autonomous **Rx Duty Cycle** state, sleeping for **300 ms** (`LORA_IDLE_SLEEP_MS`) and waking up to check the channel for **33 ms** (`LORA_IDLE_RX_MS`).
   - Clock synchronization requests are paused. The average power draw is minimized while maintaining readiness.
   - Preamble size is configured to **342 symbols** (~350 ms Time-on-Air) to guarantee overlapping the receiver's sleep cycles.

2. **`STANDBY` (Low-Latency Active Mode):**
   - Woken up on-demand from `IDLE` when the Master broadcasts a `WARM_UP` packet with a long preamble.
   - The CPU frequency scales up to **80 MHz**, keeping the PLL active and native USB CDC debugging connected.
   - The SX1262 LoRa module operates in a fast duty-cycle: sleeping for **10 ms** (`LORA_STANDBY_SLEEP_MS`) and checking the channel for **5 ms** (`LORA_STANDBY_RX_MS`).
   - Preamble size is configured to **16 symbols** (~16 ms Time-on-Air) to match the 15 ms duty-cycle period, offering low-latency, real-time trigger commands.
   - Conducts background NTP-style time synchronization requests to continuously calibrate clock drift relative to the Master.
   - **Standby Inactivity Timeout:** If no playback trigger or master interaction is received for **60 seconds**, the Slave automatically drops back to `IDLE` state to conserve power.

3. **`PLAY` (Playback Active Mode):**
   - The CPU frequency scales up to **160 MHz** (`CPU_FCK_HIGH`) to handle MP3 decoding and spatial DSP calculations in SRAM.
   - All background LoRa time synchronization traffic is completely paused. This ensures the ESP32-S3 CPU and SPI bus are fully dedicated to I2S DMA streaming, preventing buffer underruns, clicks, or pops.
   - The synchronization status is explicitly protected from timing out during playback.
   - Scales back to **80 MHz** (`STANDBY`) immediately when the playback completes.

### 3.2.2 Network-Wide Volume Propagation
- Master volume updates (configured via the serial command `v[0-100]` or external potentiometers) are stored locally on the Master.
- When the next `PLAY_TRIGGER` packet is sent to play a sound, the Master packs the current target volume gain into the payload.
- Slaves extract this volume value from the incoming LoRa packet and dynamically apply it to their audio output before decoding starts.

---

### 3.3 Measured System Energy Budget & Battery Lifetime (12.0 V Input)

To ensure the forest installation can run autonomously for at least a week, the system's power consumption has been measured and modeled using the 12.0 V battery input rail.

#### Battery Energy Capacity
*   **Battery Pack:** 3S Li-ion battery pack (Nominal: 11.1 V | Capacity benchmark: 3000 mAh / 3.0 Ah).
*   **Total Available Energy:** 11.1 V * 3.0 Ah = 33.3 Wh (or 33,300 mWh).

#### Standby Power Consumption Breakdown
*   **Downstream System Rails (3.3V):**
    *   ESP32-S3 (Light Sleep): 2.0 mA * 3.3 V = 6.60 mW
    *   LoRa SX1262 (4% Rx Duty Cycle): 0.17 mA * 3.3 V = 0.56 mW
    *   DAC PCM5102A (Standby): 0.10 mA * 3.3 V = 0.33 mW
    *   *Subtotal Downstream Power:* 7.49 mW
*   **Upstream Rails (12.0 V Input):**
    *   Downstream power converted to 12V (assuming 80% efficiency): 7.49 mW / 0.80 = 9.36 mW
    *   5V Buck Converter Quiescent Loss (measured): 0.259 mA * 12.0 V = 3.11 mW
    *   TPA3118 Amplifier Mute Current (measured): 1.49 mA * 12.0 V = 17.88 mW
*   **Total Production Standby Power:** 9.36 mW + 3.11 mW + 17.88 mW = **30.35 mW** (Equivalent battery current: ~2.53 mA)
*   **Total Debug Standby Power (No Sleep, MCU Awake, Amp Muted):** 9.50 mA * 12.0 V = **114.00 mW**

#### Audio Playback Power
*   **Active Playback Power (measured at 12V):** 60.00 mA * 12.0 V = **720.00 mW** (includes buck converter loss, active ESP32 core decoding MP3, active DAC, and active TPA3118 amplifier driving the speaker).

#### Battery Lifespan Projections

*   **Scenario 1: Continuous Standby (No Playback)**
    *   *Production Sleep Mode (30.35 mW):* 33,300 mWh / 30.35 mW = 1097.2 hours = **45.7 days**
    *   *Active Debug Mode (114.00 mW):* 33,300 mWh / 114.00 mW = 292.1 hours = **12.2 days**
*   **Scenario 2: Normal Playback Load (5-second audio clip once every 5 minutes)**
    *   *Duty Cycle:* 5s / 300s = 1.67% active playback, 98.33% standby.
    *   *Average Power:* (720.00 mW * 0.0167) + (30.35 mW * 0.9833) = 12.02 mW + 29.84 mW = **41.86 mW**
    *   *Battery Lifespan:* 33,300 mWh / 41.86 mW = 795.5 hours = **33.1 days** (over 4.5 weeks)
*   **Scenario 3: High Playback Load (5-second audio clip once every 15 seconds)**
    *   *Duty Cycle:* 5s / 20s = 25.0% active playback, 75.0% standby.
    *   *Average Power:* (720.00 mW * 0.25) + (30.35 mW * 0.75) = 180.00 mW + 22.76 mW = **202.76 mW**
    *   *Battery Lifespan:* 33,300 mWh / 202.76 mW = 164.2 hours = **6.8 days**

---

## 4. LoRa Packet Design

To keep airtime to a minimum (reducing collision probability and power consumption), packets use a compact binary format. The maximum packet size is limited to 64 bytes. Physical layer filtering is handled at the radio transceiver chip level using a private sync word configuration (`LORA_SYNC_WORD = 0x12` in `config.h`), eliminating the need for custom hardware network preamble routing bytes.

All packets are defined as packed structures and start with a 1-byte `PacketType` header field:
*   `0x01` — `SYNC_REQUEST`
*   `0x02` — `SYNC_RESPONSE` (unused fallback)
*   `0x03` — `PLAY_TRIGGER`
*   `0x04` — `NODE_A_DATA` (telemetry/debug)
*   `0x05` — `WAKE_UP`
*   `0x06` — `SYNC_BEACON`

### Packet Types & Payloads

#### 1. Sync Request Packet (`Packet Type = 0x01`)
Sent periodically by the Slaves to the Master to initiate time synchronization.
*   **PacketType** (1 Byte) — `0x01`
*   **node_id** (1 Byte) — Node ID of the sender (e.g. 1 to 4)
*   **vBat** (1 Byte) — Scaled battery voltage (Voltage * 10)
*   **seq** (4 Bytes, uint32_t) — Sequence counter
*   **t0** (4 Bytes, uint32_t) — Client Tx send timestamp
*   **Total Size:** 11 Bytes

#### 2. Sync Response Packet (`Packet Type = 0x02`)
Sent by the Master in reply to a Slave's sync request, containing round-trip timing parameters.
*   **PacketType** (1 Byte) — `0x02`
*   **seq** (4 Bytes, uint32_t) — Sequence counter matching the request
*   **t0** (4 Bytes, uint32_t) — Client Tx send timestamp
*   **t1** (4 Bytes, uint32_t) — Master Rx receive timestamp
*   **t2** (4 Bytes, uint32_t) — Master Tx reply timestamp
*   **Total Size:** 17 Bytes

#### 3. Play Trigger Packet (`Packet Type = 0x03`)
Broadcasted by the Master to trigger synchronized audio playback on one or all follower nodes.
*   **PacketType** (1 Byte) — `0x03`
*   **target_node_id** (1 Byte) — Target node selection (`0xFF` = Broadcast to all, `1-4` = target a specific Slave node)
*   **playTime** (4 Bytes, uint32_t) — Scheduled Master execution timestamp for playback start
*   **filename** (32 Bytes, char array) — Null-terminated MP3 filename to load (e.g., `/lora_sync_ok.mp3`)
*   **nodeConfigs** (16 Bytes) — Spatial configuration parameters for nodes B to E. Each configuration takes 4 bytes:
    *   **volume_gain** (1 Byte) — Target playback volume gain (0 to 255 linear scaling)
    *   **dqs_phase** (1 Byte) — Target spatial delay phase rotation angle (0 to 255 mapping to 0-360 degrees)
    *   **dfs_freq** (1 Byte) — Target frequency shifting scaling index (0 to 255 mapping to 0-2048 mHz)
    *   **dsp_mode** (1 Byte) — Target DSP mode (0 to 4)
*   **Total Size:** 54 Bytes

#### 4. Node A Custom Data Packet (`Packet Type = 0x04`)
Sent by the Master Node A (optional, for telemetry/debugging).
*   **PacketType** (1 Byte) — `0x04`
*   **seq** (4 Bytes, uint32_t) — Sequence counter
*   **timestamp** (4 Bytes, uint32_t) — Master uptime millisecond timestamp
*   **pot1** (2 Bytes, uint16_t) — Scaled ADC reading from Potentiometer 1
*   **pot2** (2 Bytes, uint16_t) — Scaled ADC reading from Potentiometer 2
*   **buttonState** (1 Byte) — Current button state (0 = pressed, 1 = released)
*   **Total Size:** 14 Bytes

#### 5. Wake-Up Packet (`Packet Type = 0x05`)
Broadcasted by the Master to wake follower nodes from low-power duty-cycled IDLE listening states.
*   **PacketType** (1 Byte) — `0x05`
*   **target_node_id** (1 Byte) — Target node selection (`0xFF` = Broadcast, `1-4` = specific node index)
*   **Total Size:** 2 Bytes

#### 6. Sync Beacon Packet (`Packet Type = 0x06`)
Broadcasted by the Master periodically (every 10 seconds) or immediately upon volume/DSP mode changes to synchronize clock offsets and dynamically update follower nodes.
*   **PacketType** (1 Byte) — `0x06`
*   **volume_gain** (1 Byte) — Master's current target volume gain (0 to 255 linear scaling)
*   **dsp_mode** (1 Byte) — Master's current DSP mode selection (0 to 4)
*   **seq** (2 Bytes, uint16_t) — Sequence counter
*   **t_master** (8 Bytes, uint64_t) — Master's high-resolution microsecond clock (`esp_timer_get_time()`) at transmit time
*   **Total Size:** 13 Bytes

---

## 5. LoRa Duty Cycle & Parameter Configurations

This section outlines the software settings that govern the range, latency, and power consumption of the LoRa (SX1262) transceiver operating in the sub-GHz band (862 - 930 MHz).

### Physical Parametric Trade-offs

*   **Frequency Allocation (862 - 930 MHz):** 
    *   European EU868 allocations (typically centered around 868.1, 868.3, or 868.5 MHz) enforce a strict 1% duty cycle limit (e.g., transmitting at most 36 seconds per hour). 
    *   Sub-GHz waves (wavelength approx. 32 to 35 cm) easily bend around tree trunks and penetrate foliage, minimizing water-absorption losses compared to 2.4 GHz.
*   **Spreading Factor (SF):** Determines the code gain. Higher Spreading Factors (SF10 - SF12) increase receiver sensitivity and range but double the packet's Time-on-Air (ToA) with each step, increasing latency and transmitter battery drain. Lower Spreading Factors (SF5 - SF7) reduce latency and save transmitter power but require a cleaner signal path.
*   **Bandwidth (BW):** Narrower bandwidth (125 kHz) limits background thermal noise, maximizing receiver sensitivity and range (+3 dB over 250 kHz). Wider bandwidth (500 kHz) decreases symbol duration, minimizing latency at the expense of range.

### LORA radio packet parameters
The LoRa frequency and modulation band are configured through 'radioModule.begin()'.

Example of LORA-settings and its parameters:

```python
int state = radioModule.begin(868.0, 250.0, 7, 5, 0x12, 10, 8);
```

**What the Arguments Represent:**
* **Frequency (Ex: 868.0):** The center carrier frequency in MHz. We can set this to any value between 862.0 and 930.0 (in steps of 1 Hz in the hardware). Note: EU868 = 863–870 MHz.
* **Bandwidth (Ex: 250.0):** The channel bandwidth in kHz. Available options for SX1262:
  * 7.81 kHz (Narrowest)
  * 10.42 kHz
  * 15.63 kHz
  * 20.83 kHz
  * 31.25 kHz
  * 41.67 kHz
  * 62.50 kHz
  * 125.0 kHz (Standard)
  * 250.0 kHz
  * 500.0 kHz (Widest)
* **Spreading Factor (Ex: 7):** Chirps per Symbol: Doubles with each SF-level. Symbol Duration doubles with each step. Receiver Sensitivity (Range) improves by approximately 2.5 dB to 3 dB per step. Available options:
  * SF5 (Lowest Spreading Factor - Ultra-fast, shortest range). 32 chirps/symbol
  * SF6. 64 chirps/symbol
  * SF7 (Default / Balanced). 128 chirps/symbol
  * SF8. 256 chirps/symbol
  * SF9 (Recommended for dense foliage at long distances). 512 chirps/symbol
  * SF10. 1024 chirps/symbol
  * SF11. 2048 chirps/symbol
  * SF12 (Highest Spreading Factor - Slowest, longest range). 4096 chirps/symbol
* **Coding Rate (Ex: 5):** Coding Rate (CR) determines the amount of Forward Error Correction (FEC) applied to the packet's payload. Coding Rate = 4 / (4 + N) where N represents the number of parity bits added to every 4 bits of user data. Available options:
  * 5: 1 bit (default). Airtime overhead: 25%
  * 6: 2 bits. Airtime overhead: 50%
  * 7: 3 bits. Airtime overhead: 75%
  * 8: 4 bits. Airtime overhead: 100%
* **Sync Word (Ex: 0x12):** The physical layer synchronization signature byte. Examples:
  * 0x34: Public Sync Word (LoRaWAN networks like TrackerD-LS)
  * 0x2B: Meshtastic networks (like T-Echo Lite)
  * 0x12: Our private Sync Word (forestChirp network)
* **Output Power (Ex: 10):** Transmit power in dBm, ranging from -2 dBm to 22 dBm. Available options:
  * -9 dBm = ~0.13 mW. Chip current consumption ~20-30 mA (~100 mW @ 3.3 V)
  *  0 dBm = 1.0 mW. 
  * 10 dBm = 10 mW (Selected). Ca 45 mA chip draw (~150 mW @ 3.3 V)
  * 14 dBm = 25 mW (Max EU868 limit)
  * 17 dBm = 50 mW
  * 22 dBm = 158 mW (Max). 118 mA chip draw (~118 mW @ 3.3. V)
* **Current Preamble Symbols (Ex: 8):** Physical layer preamble symbols to use. Range 8 - 65 535 symbols, default 8. Needed for radio sync and AGC locking. Correlate this with sleep windows in receivers, depending on bandwidth and spread factor. 

### LORA PHY packet layout
The physical layer (OSI level 1) LORA packet is variable in length depending on the configuration, and has this structure:
* **Phy_Preamble:** 8 - 65 535 symbols, default 8 symbols. 
* **Explicit Header:** (Optional) Default 1 byte telling how long the payload is. Can be disabled by using 'implicit header mode'.
* **User Payload:** 0 - 255 bytes, limited by SX1262 FIFO-buffer. Contains the actual data, in any format we want.
* **CRC:** 2 bytes. Cyclic redundancy check for error detection. Automatically calculated/checked at transmitter/receiver. Can be disabled to save data, but high risk of message corruption.

### LORA data packet parameters
The data link layer (OSI level 2) represent the 'User Payload' in the LORA PHY packet. The SX1262 does not care about data packet, so all functions need to be evaluated in ESP32 software. Data packet can be designed in any way the user wants. For our project, it is designed like this:
* **Data_Preamble:** 1 byte. Unique 'network' address.
* **Sender_ID:** 1 byte. Who's sending? Unique node ID.
* **Packet type:** 1 byte. What kind of data is being sent? E.g. 'time sync', 'trigger', etc.
* **SequenceNo:** 2 bytes. Incremental counter decided by the sender (master). The receivers use this when sending answers to keep track of what message is being parsed and answered to.  
* **Data:** Variable length. Depends on the packet type. E.g. Master timestamp. What mp3-file to play. What volume gain to use. 


### LORA data packet parameters
..

### Spreading Factor & Bandwidth Reference Table

*   **Symbol Duration Formula:** `Ts = (2^SF) / Bandwidth` (in milliseconds)
*   **Coding Gain Reference:** Expressed as the minimum Signal-to-Noise Ratio (SNR) required for the receiver to lock onto the signal. A lower (more negative) SNR limit represents higher coding gain (greater ability to decode signals buried in background noise).

| Spreading Factor (SF) | Min. SNR Limit (Coding Gain) | Symbol Duration at 125 kHz BW | Symbol Duration at 250 kHz BW | Symbol Duration at 500 kHz BW | Relative Range Performance |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **SF5** | -2.5 dB | 0.256 ms | 0.128 ms | 0.064 ms | Very Short (Line-of-sight only) |
| **SF6** | -5.0 dB | 0.512 ms | 0.256 ms | 0.128 ms | Short (Near line-of-sight) |
| **SF7** | -7.5 dB (Baseline) | 1.024 ms | 0.512 ms | 0.256 ms | Medium (Good for short forest runs) |
| **SF8** | -10.0 dB (+2.5 dB) | 2.048 ms | 1.024 ms | 0.512 ms | Medium-Long |
| **SF9** | -12.5 dB (+5.0 dB) | 4.096 ms | 2.048 ms | 1.024 ms | Long (Optimal for foliage) |
| **SF10** | -15.0 dB (+7.5 dB) | 8.192 ms | 4.096 ms | 2.048 ms | Very Long |
| **SF11** | -17.5 dB (+10.0 dB)| 16.384 ms | 8.192 ms | 4.096 ms | Extreme |
| **SF12** | -20.0 dB (+12.5 dB)| 32.768 ms | 16.384 ms | 8.192 ms | Maximum (High airtime / high latency) |

### Receiver Duty Cycle Design

To operate on battery for weeks, the nodes utilize a receiver duty cycle (Rx Duty Cycle). The receiver sleeps for `LORA_SLEEP_MS`, then wakes up briefly to listen for `LORA_RX_MS`. 

To guarantee that the receiver catches a packet, the transmitter must send a preamble long enough to bridge the receiver's sleep window:
`Preamble Duration = Preamble Symbols * Symbol Duration` where `Symbol Duration = (2^SF) / Bandwidth`
`Required: Preamble Duration >= Sleep Window + Rx Window`

### Scenario Configuration Matrix

| Parameter | Scenario A: "Low Power"<br>(Target Latency: ~1 sec) | Scenario B: "Low Latency"<br>(Target Latency: ~100 ms) | Scenario C: "Ultra-Low Latency"<br>(Target Latency: ~10 ms) |
| :--- | :--- | :--- | :--- |
| **Spreading Factor (SF)** | **SF9** (Medium-high range) | **SF7** (Balanced / Default) | **SF5** (Ultra-fast) |
| **Bandwidth (BW)** | **125 kHz** (Max sensitivity) | **125 kHz** (Balanced) | **500 kHz** (Max speed) |
| **Symbol Duration** | 4.096 ms | 1.024 ms | 0.064 ms |
| **LORA_SLEEP_MS** | **980 ms** | **80 ms** | **8 ms** |
| **LORA_RX_MS** | **20 ms** | **20 ms** | **2 ms** |
| **Rx Duty Cycle Ratio** | 2.0% active | 20.0% active | 20.0% active |
| **Preamble Symbols** | **245 symbols** (approx. 1003 ms) | **98 symbols** (approx. 100.3 ms) | **157 symbols** (approx. 10.05 ms) |
| **Time-on-Air (ToA)** | approx. 1.25 seconds | approx. 125 ms | approx. 12 ms |
| **Receiver Sensitivity** | **-131.5 dBm** (Excellent range) | **-126.5 dBm** (Very good range) | **-112.0 dBm** (Short range / line-of-sight) |
| **MCU Sleep State** | **Deep Sleep** (wakes 1x per sec) | **Light Sleep** (wakes 10x per sec) | **No Sleep** (high transition overhead) |
| **Standby Power (at 12V)** | **~1.75 mA** (including amp mute) | **~2.53 mA** (including amp mute) | **~9.50 mA** (MCU stays awake) |
| **Estimated Forest Range** | **400 - 800 meters** | **250 - 450 meters** | **50 - 100 meters** |

## LoRa-WAN reference settings
Since other LoRa-WAN units will be on the premises, it is good to map out their radio settings.

Here's a summary of the assumed settings for other LoRa-WAN units:

* Standard LoRaWAN is not a single point-to-point frequency; it relies on regional profiles, Adaptive Data Rate (ADR), and network-assigned channels. However, there are mandatory defaults for standard public networks and the physical (PHY) layer settings.
* Europe (EU868 - default for your location): Devices must support three default channels for Join-Requests: 868.1, 868.3, and 868.5 MHz.
* LoRaWAN supports Spreading Factors from SF7 to SF12.
* Sync WordThe 
  * Public LoRaWAN Default: 0x34 (for Semtech SX127x) or 0x3444 (for SX126x). Public networks like The Things Network use this sync word universally.
  * Private Network Default: 0x12 (for SX127x) or 0x1424 (for SX126x).
  * Caution: Standard LoRaWAN protocol operations generally mandate the use of the public sync word (0x34).
* Other Mandatory Physical (PHY) Defaults
  * Bandwidth: Fixed at 125 kHz for default/join channels in most regions.
  * Coding Rate (CR): 4/5
  * Preamble Length: 8 symbols
  * CRC: Enabled

---

## 6. Firmware & Performance Optimizations

### A. Decoupled Dual-Core CPU Partitioning
To maintain real-time audio playback without glitching (clicks/pops) during intensive wireless events, execution is split across the ESP32-S3's dual cores:
*   **Core 0 (LoRa & Time Synchronization):** Runs the LoRa transceiver operations (`task_lora` at priority 5). This keeps synchronization beacons and clock offsets calculated with high temporal precision, unaffected by MP3 decoding or logging.
*   **Core 1 (Audio & Main Logic):** Runs the main loop, MP3 software decoding, the high-frequency I2S DMA pipeline, serial console commands, and the button/LED polling loop (`task_buttons_leds` at priority 1).
*   **Safety Guards:** Multi-core SPI access is serialized using a binary semaphore mutex (`SpiLock`). Shared state variables are marked `volatile` to prevent multi-core cache inconsistencies.

### B. Non-Blocking Circular Log Buffer (RingBufferLogger)
Writing output directly to the native USB CDC serial port (`Serial.print`) blocks execution for 10–20 ms per call if a host terminal is disconnected or slow to read. In real-time audio systems, this scheduling blockage starves the I2S DMA channel, causing stuttering.
*   **Implementation:** The system wraps standard logs in an 8 KB circular buffer (`RingBufferLogger`).
*   **Non-Blocking Logic:** Messages are written asynchronously to RAM. If the buffer fills, a single `\n[OVF]\n` marker is prepended and old logs are overwritten.
*   **Deferred Flushing & USB CDC Connection Latency:** The buffer is flushed to the physical USB CDC console on Core 1 when `(bool)::Serial` returns true. Because native USB CDC connection requires the host OS to detect the device and negotiate a virtual COM port handshake upon reset/boot, there is a connection latency of several hundred milliseconds to a few seconds. The circular buffer ensures early boot messages (such as filesystem initialization, sensor status, or initial potentiometer diagnostic readings) are preserved in RAM and successfully dumped once the monitor connects, preventing data loss before the connection is established.

---

## 7. Virtual File System, Hybrid Storage, and File Categorization

To support dynamic audio uploads without dynamic memory fragmentation or wearing out internal flash write cycles, the firmware integrates a hybrid abstraction layer over Flash and PSRAM storage volumes.

### A. Hybrid Storage Architecture
The nodes utilize a unified virtual file layer through the `file_storage` module:
*   **Flash Partition (LittleFS):** Built-in 8 MB flash houses a ~4.8 MB LittleFS partition. This partition holds default diagnostic warning tracks, boot chimes, and preloaded baseline bird calls. Writing to this partition is read-only during normal runtime and is only flashed during firmware uploads.
*   **PSRAM Arena (RAM Storage):** A dedicated 6 MB contiguous block of the on-board 8 MB Octal PSRAM acts as a volatile write-capable file storage volume. Audio files are dynamically written to this arena via the OTA web interface.
*   **Shadowing & Overriding:** When checking for or playing a file (e.g. `playSound("/Bofink-01.mp3")`), the storage controller queries the PSRAM file index first. If found, it routes playback from PSRAM; otherwise, it falls back to the Flash (LittleFS) file. This allows dynamic OTA overrides of on-board assets without flash wearing.

> [!WARNING]
> **PSRAM Volatility & Reset Behaviors:**
> Because PSRAM is volatile Dynamic RAM (DRAM), it requires active clocking and refresh commands from the ESP32-S3's internal memory controller to retain its charges:
> *   **Software watchdogs / reboots (`ESP.restart()`):** Power and clocking are maintained continuously. Data is **fully preserved** and restored cleanly on boot using the Magic Word signature.
> *   **Hardware Reset Button (EN to GND):** Pulls the microcontroller's enable pin low, shutting down the memory controller. Without active refresh cycles, the DRAM cells leak charges and corrupt within milliseconds, causing complete data loss.
> *   **Power Cycles:** Disconnecting the battery or cutting the 5V/3.3V rail immediately clears the volatile DRAM cells.

*   **Contiguous Compaction:** If a file is deleted from PSRAM, all subsequent file data blocks are shifted left in memory via a quick `memmove()`, keeping free space fully contiguous at the end of the block and preventing heap fragmentation.

### B. Emulated Directory Structure & File Categorization
To organize audio assets by theme or species, the system parses categories dynamically from the filename structure:
1.  **Directory Paths (using Slashes):** File paths containing a slash (e.g. `Bofink/01.mp3` or `/Spov/forest-evening.mp3`) assign the folder prefix (`Bofink` or `Spov`) as the category/theme.
2.  **Flat Filenames (using Hyphens):** Flat filenames containing a hyphen (e.g. `Bofink-01.mp3` or `Sommargylling-09.mp3`) parse the prefix before the hyphen as the category (e.g. `Bofink` or `Sommargylling`).
3.  **Fallback:** Flat filenames without directories or hyphens default to the `"general"` category.

### C. Special Case: System Sounds
Specific files are hardcoded as system sounds:
*   `initialized.mp3` (boot chime)
*   `battery_high.mp3`, `battery_medium.mp3`, `battery_low.mp3` (battery status voice notifications)
*   `lora_sync_ok.mp3`, `radio_failed.mp3` (connection indicators)

These files are dynamically mapped to the `"system"` category. The random selector `getRandomNonSystemFile()` queries the file catalog and excludes files categorized as `"system"`, ensuring system warning signals and chime files are never played during random bird playback events.

---

## 8. On-Demand Wi-Fi DLNA/UPnP Audio Streaming

To allow direct real-time audio casting from Android devices (e.g., using BubbleUPnP or AirMusic) while preserving battery power in the field, the firmware supports an on-demand **DLNA/UPnP Media Renderer Mode**.

### A. Power-Saving Isolation & Mode-Shifting
*   **Disabled by Default:** The ESP32-S3 Wi-Fi radio is kept **fully powered off** (`WIFI_OFF`) during normal LoRa operation, ensuring that nodes only draw power for the low-duty-cycle LoRa sync loop.
*   **LoRa Suspension:** When DLNA mode is activated, the LoRa radio is placed into low-power sleep mode (`TimeSyncLoRa::sleep()`), and the background updates polling loop (`TimeSyncLoRa::update()`) is bypassed. This eliminates SPI conflicts between the LoRa module and other peripherals during Wi-Fi streaming.
*   **Automatic Fallback:** If the node fails to connect to any configured Wi-Fi network within 8 seconds, it automatically disables the Wi-Fi radio and reverts to standard LoRa standby mode.

### B. Mode Activation Triggers
The node can be toggled between LoRa Standby Mode and DLNA Streaming Mode via two interfaces:
1.  **Button Double-Click:** Tapping the physical on-board or external button twice triggers `toggleDlnaMode()`.
2.  **Serial CLI Command:** Sending `dlna` via the serial console toggles the mode.

### C. Safe Wi-Fi Credentials Storage
*   **Git Exclusion:** SSIDs and passwords are saved in [firmware/main_all_nodes/wifi_credentials.h](../firmware/main_all_nodes/wifi_credentials.h). This file is ignored by the repository's `.gitignore` rules to prevent private credentials from being pushed to public source control.
*   **Example Template:** A template file [firmware/main_all_nodes/wifi_credentials.h.example](../firmware/main_all_nodes/wifi_credentials.h.example) is provided to demonstrate the required SSID configuration array.

### D. Lightweight DLNA & SSDP Implementation
Rather than importing heavy external audio libraries that conflict with our existing audio decoder symbols, the node implements a lightweight, native DLNA stack:
*   **SSDP Discovery (UDP 1900):** Listens on the multicast IP `239.255.255.250` port `1900` for search queries matching `urn:schemas-upnp-org:device:MediaRenderer:1`. It also broadcasts `ssdp:alive` notify messages upon connection, and `ssdp:byebye` messages when disconnecting.
*   **HTTP SOAP Service:** Reuses the global `WebServer` on port 80 to parse AVTransport soap commands:
    *   `SetAVTransportURI`: Extracts the target MP3/WAV streaming URL.
    *   `Play`: Instructs the decoder to start playing the URL.
    *   `Stop` / `Pause`: Suspends audio playback.
    *   `GetTransportInfo`: Replies with the current playback status (`PLAYING` or `STOPPED`).
*   **Network Jitter Buffering:** Streaming URLs are routed to `playSoundFromURL(url)` which instantiates `AudioFileSourceHTTPStream` wrapped in an enlarged **8 KB** `AudioFileSourceBuffer`, isolating the real-time I2S DMA channel from Wi-Fi network latency spikes.

---

## 9. Stability, Clock, and Memory Self-Detection

To ensure high reliability in field deployments under varying temperature, battery, and hardware variations, the software implements low-level clock and memory stability controls:

### A. I2S Clock Optimization & Dynamic Frequency Recalibration
During real-time MP3 decoding on Core 1, the ESP32-S3 uses highly optimized assembly routines for fast floating-point processing.
*   **The Conflict:** The ESP32-S3 does not support a dedicated physical APLL (Audio PLL) block like the original ESP32. Setting `.use_apll = true` (or `APLL_ENABLE`) on the ESP32-S3 causes a fatal hardware register access panic during driver initialization, crashing the system. Shifting the CPU frequency dynamically between 80 MHz (standby) and 160 MHz (playback) also shifts internal APB dividers, causing pitch shifts.
*   **The Solution:** The system initializes the I2S driver with `APLL_DISABLE`, routing clocks safely through the System PLL (PLL_D2/APB). To prevent pops and clicks from repeated hardware resets, the sample rate is updated dynamically at runtime via the fast ESP-IDF `i2s_set_clk` register calculation instead of a full driver reinstall. An idempotency check (`currentSampleRate == hz`) bypasses duplicate rate updates, and the CPU frequency is scaled to 160 MHz *prior* to starting the MP3 decoder so that the clock dividers remain static throughout playback. Additionally, during scheduled playbacks, `ConsumeSample()` streams zero-sample digital silence to keep the I2S DMA FIFO active and clock multipliers locked, eliminating underflow glitches.

### B. Runtime PSRAM BIST (Built-In Self-Test) & SRAM Routing
The ESP32-S3 features an internal memory controller that manages external Octal SPI (OPI) PSRAM at 80 MHz. Under maximum LoRa transmission load (+22 dBm) or due to manufacturing/thermal fatigue of the co-packaged silicon micro-bonds, the high-speed OPI bus can suffer from signal integrity issues or bit corruption.
*   **BIST Sweep:** During boot, `file_storage.cpp` executes a non-destructive verification sequence by allocating a 4KB test block in `MALLOC_CAP_SPIRAM` and performing a sweep with alternating bit patterns (`0x55`, `0xAA`, `0x00`, `0xFF`).
*   **Dynamic Heap Routing:** 
    *   If the BIST passes, `psramOk` is set to `true`, mounting the 6 MB dynamic volatile storage volume and allocating the audio streaming buffers in PSRAM.
    *   If the BIST fails, the 6 MB arena is skipped, and the audio streaming buffers are dynamically allocated in internal **SRAM** using standard `malloc()`, ensuring stable fallback operation.

This runtime detection enables a **single unified firmware build** to run safely across all hardware variants, automatically adapting its memory footprint without custom compiler configurations.




