# forestChirp

**Fancy synchronized forest chirps - An outdoor audio experience**

[![License: AGPL v3](https://img.shields.io/badge/License-AGPL_v3-blue.svg)](LICENSE)

This project is licensed under the **GNU Affero General Public License Version 3** (AGPL-3.0). See the [LICENSE](LICENSE) file for the full text.

## Project Overview
forestChirp is a DIY audio art installation consisting of five wireless, battery-powered audio nodes (speakers). These nodes are designed to be hung in trees within a forest environment to produce sounds that mimic birds chirping and other natural forest sounds.

### The Twist
There is a humoristic twist to the installation: every now and then, the "bird sounds" will go bonkers and sing surprising melodies. These can happen in or out of sync with each other (e.g., singing in canon or in/off harmonic), chirping to the tune of known melodies, or even sounding like animals that are not natural to the local habitat.

## Goals
This project is primarily focused on designing the **hardware** required to facilitate this art installation. The hardware needs to be:
- **Wireless:** Capable of communicating or syncing over the air.
- **Battery-powered:** Able to sustain operation outdoors without wired power.
- **Weather-resistant:** Suitable for hanging in trees.

*More details on the software implementation will be added as the project progresses.*

## Regional factors
Installing the hardware in the county of Skåne or Småland, Sweden, EU, implies a few things:
- LORA frequencies must adhere to EU868 (Europe, 863–870 MHz): Typically centered around 
  - 868.1 MHz
  - 868.3 MHz
  - 868.5 MHz
- EU regulations enforce a strict 1% duty cycle limit on most channels (e.g., transmitting at most 36 seconds per hour). 
- The forest is expected to be a mixed pine forest, combining coniferous pines with other tree types, such as spruce, fir, and broadleaf deciduous trees (birch, oak, or beechand leaf).
- Weather-wise, expect 15-30°C, occasional rain. The forest floor is covered with moss. Trees will provid protection from direct rain, wind, and sun.
- There will be other LORA-nodes on the premises. Example modules/projects used (found on Borderland Discord):
  - TrackerD-LS -- LoRaWAN Asset Tracker https://www.dragino.com/products/tracker/item/316-trackerd-ls.html
  - T-Echo Lite https://lilygo.cc/en-us/products/t-echo-lite
  - bl-doet-tracker-fw repo: https://github.com/lexszero/bl-doet-tracker-fw/tree/dev/tracker

# Hardware Components
To build the 5 audio nodes, the following hardware components have been selected:

## Microcontroller and Communication
**[ESP32-S3 with LoRa 868 MHz](https://www.aliexpress.com/item/1005008094638318.html):** Serves as the main brain for processing audio and controlling logic, with LoRa providing long-range wireless communication to sync nodes.
- XIAO / WIO-S3-Plus
  - Espressif ESP32S3R8 32-bit, dual-core, Xtensa CPU @ 240 MHz
    - Internal ROM: 384 KB
    - Internal SRAM: 512 KB
    - Internal RTC SRAM: 16 KB
    - Internal 4096-bit eFuse memory, up to 1792 bits for users
  - Module flash: 8 MB flash (non-volatile memory)
  - Module PSRAM: 8 MB PSRAM (volatile memory)
  - Thumb-sized Compact Design: 21 x 18mm
  - Has an SMD board-to-board (B2B) connector populated (which is not present on the standard XIAO ESP32-S3)
  - 2.4GHz Wi-Fi and BLE 5.0 dual wireless communication
  - Native USB serial port emulator
  - User-LED (GPIO21)
  - User button ("boot" = GPIO0)
  - Reset button
- WIO-SX1262 LoRa Module
  - Semtech SX1262
  - Supports 862-930 MHz
  - TXOP = 22dBm@862-930MHz
  - Sensitivity = -136.73 dBm for SF12 with 125KHz BW, included line loss
  - SPI Interface through B2B connector with XIAO/WIO-S3
  - On-board button (GPIO21)
  - On-board user-LED (GPIO48)

## Audio Storage
The system supports dual audio storage options to balance battery efficiency and library capacity:
*   **Internal Flash Memory (LittleFS):** Utilizes the onboard 8 MB flash. A ~3.8 MB LittleFS partition holds critical system files (startup tones, battery warnings, offline notifications) and default bird calls. This ensures basic operation is always functional.
*   **Expanded Micro-SD Card Storage (SPI):** For a richer audio library, nodes support external Micro-SD card modules connected to the shared SPI bus (D8/D9/D10) using D0 as the dedicated Chip Select.

### Micro-SD Card Formatting and Usage
To ensure the files are read correctly by the ESP32-S3 and do not cause system failures:
1.  **File System Format:**
    *   The card must be formatted using the **FAT32** (or FAT16 for cards under 2GB) file system. *NTFS, ExFAT, or ext4 are not supported.*
    *   For cards larger than 32GB, the default Windows formatter utility will restrict formatting to ExFAT. You must use a utility like the official **SD Association Memory Card Formatter** (recommended) or Rufus to force FAT32 formatting.
2.  **Allocation Unit Size (Cluster Size):**
    *   Leave this at the default Windows setting (typically **32 KB**). Do not force a 512-byte cluster size, as larger clusters improve read latencies and reduce drive wear.
3.  **File Structure:**
    *   Store `.mp3` audio files in the card's root directory or subdirectories.
    *   Files are indexed recursively during boot. Avoid directory paths longer than 64 characters to fit in the dynamic catalog.

## Audio Processing and Amplification
- **[PCM5102A I2S Audio DAC Module](https://www.aliexpress.com/item/1005012309127592.html):** Converts the digital audio signal from the ESP32 to a high-quality analog signal.
- **[TPA3118 Mono Audio Amplifier Module](https://www.aliexpress.com/item/1005006733031132.html):** Amplifies the analog audio to drive the speaker.

Selected Speakers:
- **[Visaton FR 8 WP-8 Audio Driver](https://www.soundimports.eu/en/visaton-fr-8-wp-8.html):** Weather-resistant, 8 Ohm, full-range 8 cm driver. (Purchased: 8)
- **[Visaton FR 8 WP-4 Audio Driver](https://www.soundimports.eu/en/visaton-fr-8-wp-4.html):** Weather-resistant, 4 Ohm, full-range 8 cm driver. (Purchased: 2)
- **[Visaton 5070 polyester speaker damping](https://www.soundimports.eu/en/visaton-5070.html):** (Purchased: 1)

### Hardware modifications
- (optional) Audio power amp: De-solder SMD-resistor R27 to change gain from 32 dB to 20 dB. This will lower noise floor and increase audio dynamic range.
- (optional) Autio power amp: Solder a 22 kOhm resistor from pin header MUTE (+) to GND. Now the MUTE signal becomes dual-purpose voltage measurement, since it is voltage-divided by the internal 100 kOhm + 1 kOhm pul-up resitors to 12 V. When power amp is active (not pulled to ground), read it with a 3.3 V-compatible ADC input pin (any ESP32 analog input).
- DAC: Hard-solder XSMT to HIGH (3.3. V), and FLT, DEMP, FMT and SCK to LOW.
- (optional) potentiometers for debugging and/or hardware audio gain and "DSP-mode": 10k linear or rotary potentiometers with additional 10kOhm resistors connected to either end (3.3V & GND).  


### Power Source
- **[18650 Li-ion Cells](https://www.aliexpress.com/item/1005012522320501.html):** 3500 mAh discharge INR18650-MJ1 3.7 V rechargeable.
- **[18650 3S Battery Cell Holder](https://www.aliexpress.com/item/1005010370197901.html):** Battery holder with simple charging controller for three 18650 cells connected in series, providing a ~11.1V to 12.6V power supply, which is well-suited for driving the TPA3118 amplifier. (Purchased: 4)
- **[18650 3S Battery Cell Holder](https://www.aliexpress.com/item/1005010478463080.html):** Battery holder for three 18650 cells in series (3S1P), providing 11.1V to 12.6V. (Purchased: 4)
- **[DC-DC Buck Converter Module (5V-30 V to 5 V, 3 A)](https://www.aliexpress.com/item/1005006386474036.html):** Regulates the 12V battery power rail down to a stable 5.0V to power the ESP32-S3 and the PCM5102A DAC with up to 96% efficiency. (Purchased: 6)

### Enclosure
The enclosure is constructed from various 75 mm plastic pipes to create a flexible, air-tight, and weather-resistant casing that can be hung in trees:
- [Flexible bend (75 mm)](https://www.biltema.se/bygg/vvs/sanitet-och-vatten/avlopp/inomhusavlopp-graa/inomhusavlopp-graa-75-mm/avloppsboj-flex-75-mm-2000059000)
- [87° bend (75 mm)](https://www.biltema.se/bygg/vvs/sanitet-och-vatten/avlopp/inomhusavlopp-graa/inomhusavlopp-graa-75-mm/avloppsboj-87-75-mm-2000058976)
- [Slip coupling (75 mm)](https://www.biltema.se/bygg/vvs/sanitet-och-vatten/avlopp/inomhusavlopp-graa/inomhusavlopp-graa-75-mm/avloppsror-skjutmuff-75-mm-2000059003)
- [End plug (75 mm)](https://www.biltema.se/bygg/vvs/sanitet-och-vatten/avlopp/inomhusavlopp-graa/inomhusavlopp-graa-75-mm/avloppsror-andstopp-75-mm-2000059011)
- See more detailed BOM / purchase list in [docs/datasheets/Pipe fittings/pipes.xlsx](docs/datasheets/Pipe%20fittings/pipes.xlsx).

### Misc electronics
- 1 x Push button (with built-in status LED) ([Amazon Link](https://www.amazon.se/dp/B0F29624H6?ref=ppx_yo2ov_dt_b_fed_asin_title)). 12 mm diameter, active-LOW push-button with active-HIGH status LED.

## Hardware Architecture

For detailed assembly instructions, pinout tables, and wiring advice, refer to the **[Connection Diagram & Assembly Guide](docs/connection_diagram.md)**.

The following diagram illustrates how the chosen modules connect to each other, including the specific GPIO pins on the XIAO ESP32-S3 used to control the audio, LoRa, power, button, and status LED.

```mermaid
flowchart TD
    %% Define Nodes
    Batt[3S 18650 Battery Pack<br>11.1V - 12.6V]
    Buck[DC/DC Buck Converter<br>12V to 5V]
    R_ext[Telemetry Resistor<br>22k Ohm Pulldown]
    
    subgraph UI [User Interface]
        Button[Push Button<br>Active-LOW]
        LED[Status LED<br>Active-HIGH]
    end
    
    subgraph Control [Control & Comm]
        ESP[XIAO ESP32-S3]
        LoRa[Wio SX1262 LoRa]
    end
    
    subgraph Audio [Audio Processing]
        DAC[PCM5102A I2S DAC]
        Amp[TPA311x Mono Amplifier]
        Spk1((Visaton FR 8 WP))
        Spk2((Visaton FR 8 WP))
    end

    %% Power Routing
    Batt -- 12V VCC --> Amp
    Batt -- 12V VCC --> Buck DC/DC
    Buck -- 5V VCC --> ESP
    Buck -- 5V VCC --> DAC
    
    %% Ground Routing
    Batt -. GND .-> Buck
    Batt -. GND .-> Amp
    R_ext -. GND .-> Buck
    Buck -. GND .-> ESP
    Buck -. GND .-> DAC
    %% Signal Routing (Decoupled layout)
    ESP -- "GPIO 6 (D5) -> BCLK" --> DAC
    ESP -- "GPIO 4 (D3) -> LRCK" --> DAC
    ESP -- "GPIO 5 (D4) -> DIN" --> DAC
    
    %% LoRa is pre-wired on the XIAO kit, but we show logical connection
    ESP <-->|"Internal SPI (SCK, MISO, MOSI, NSS)"| LoRa
    
    %% Audio Routing
    DAC -- "Analog Audio L-Out -> IN" --> Amp
    Amp -- "Amplified Signal (+/-)" --> Spk1
    Amp -- "Amplified Signal (+/-)" --> Spk2
    
    %% Power Management & Telemetry (Dual-Use)
    ESP <-->| "GPIO 3 (D2) - SD & ADC (1/5.59 Divider)" | Amp
    Amp --- R_ext
    
    %% User Interface Connections
    Button -- "Button Press -> GPIO 44 (D7)" --> ESP
    ESP -- "LED Drive -> GPIO 43 (D6)" --> LED
 
    %% Potentiometers
    Power3V3[3.3V Rail] --> Pots[Pots VCC]
    Pots -- "GPIO 1 (D0) -> Pot1 Wiper (DQS)" --> ESP
    Pots -- "GPIO 2 (D1) -> Pot2 Wiper (DFS)" --> ESP
 
    classDef power fill:#f9d0c4,stroke:#333,stroke-width:2px;
    classDef logic fill:#d4e6f1,stroke:#333,stroke-width:2px;
    classDef audio fill:#d5f5e3,stroke:#333,stroke-width:2px;
    classDef ui_cls fill:#fef9e7,stroke:#333,stroke-width:2px;
    
    class Batt,Buck,R_ext power;
    class ESP,LoRa logic;
    class DAC,Amp,Spk1,Spk2 audio;
    class Button,LED ui_cls;
    class Pots ui_cls;
```

---

## Development challenges and notes

* **Hands-Free Flashing:** The project is configured with `upload_flags = --no-stub` in `platformio.ini` to bypass conflicts between the esptool RAM helper stub and the DAC connections on GPIO 43/44 (old layout), enabling 100% hands-free automatic flashing.
* **Decoupled Pin Design (B2B Underside Pins):** Stacking the XIAO ESP32-S3 on the Wio-SX1262 LoRa expansion board via the underside Board-to-Board (B2B) connector routes the radio's control lines directly to the underside GPIOs (GPIO 41 for NSS, GPIO 39 for DIO1, GPIO 42 for NRST, and GPIO 40 for BUSY). This decouples the radio from the side edge pins, leaving pins **D0, D1, D2, D3, and D4 completely free** for other functions on every node. It was initially believed that the pins on the WIO-board were 1:1 mapped to the XIAO-pins, which is not true at all. See **[test_log.md](docs/test_log.md)** for correct pinout according to datasheets and schematics.

### Persistent audio distortion
It occurs across all DSP configurations (regardless of audio post-processing, filters, digital gain).

**Debugging of distortion problem:**
1. **Amplifier is Clean:** Head-to-head testing using headphones connected directly to the DAC's on-board 3.5 mm output jack confirms the distortion is present at the DAC's line out, ruling out the TPA3118 amplifier as the source of the distortion. 
2. **Not a Hardware Defect:** Swapping the DAC module for an identical unit results in the exact same distortion.
3. **I2S Pin Configuration:** Clocks and data are routed to pins **D5 (BCLK)**, **D3 (LRCK)**, and **D4 (DIN)**, running in 3-wire PLL mode to completely free and reserve pins D8/D9/D10 for LoRa SPI.
4. **4-wire mode:** Connecting the DAC SCK to ESP32 did not alleviate the distortion: The DAC PLL seem to work.
5. **DAC VNEG Sag:** The negative charge pump rail on the DAC (Pin 5) sags from -3.3 V during silence to -2.2 V during playback (under a light >1M Ohm load). This might introduce DC offset and distortion. 
6. **I2C clocking**: The ESPAudio library has built-in support to package and clock the audio data through I2S. When bypassing this function, and manually packing and sending the data through Espressif's I2S-functions, the distortion disappeared. This was found when testing to change the DAC word-length from 16 bits to 24 or 32 bits (which is not inherently supported by ESP-audio library?).

---

## Serial CLI and COM Settings

To connect to any of the nodes (Master or Followers) via a serial console, use the following port configuration:

### COM Port Settings
* **Baud Rate:** `115200`
* **Data Bits:** `8`
* **Parity:** `None`
* **Stop Bits:** `1`
* **Flow Control:** `None`
* **DTR (Data Terminal Ready):** **Asserted / HIGH** (Mandatory to allow serial outputs to flow from the ESP32-S3's native USB CDC PHY).
* **RTS (Request to Send):** **Deasserted / LOW**

### Available CLI Serial Commands

Commands must be terminated with a newline character (`\n` or `\r\n`).

| Command / Format | Parameters | Scope | Description |
|---|---|---|---|
| **`help`**, **`h`**, **`?`** | None | All | Prints the system welcome message and diagnostic boot details. |
| **`catalog`**, **`ls`** | None | All | Prints a catalog of all stored audio files across both internal SPI Flash (LittleFS) and external PSRAM. |
| **`test_storage`** | None | All | Executes the storage subsystem self-test, verifying LittleFS mounts, PSRAM write/read cycle integrity, checksum checks, and deletes test artifacts. |
| **`p`** | None | All | Simulates a physical hardware button single-click event. On the Master, this triggers or stops synchronized broadcast playback across the network. |
| **`dlna`** | None | All | Toggles the background DLNA / UPnP media renderer module on or off. |
| **`v<volume>`** | **`<volume>`**: integer (`0` to `100`) | All | Sets the playback volume percentage. On Master, immediately broadcasts a `SYNC_BEACON` packet over LoRa to update all follower nodes in real-time. Example: `v50` sets volume to 50%. |
| **`d<delay>`** | **`<delay>`**: integer (`0` to `1000` ms) | Master | Sets the Master playback scheduling offset delay. Followers use this delay to sync their playback start times. Example: `d200` schedules playback 200 ms in the future. |
| **`m<mode>`** | **`<mode>`**: integer (`0` to `4`) | All | Sets the active DSP audio filtering mode (`0`=HPF & Gain, `1`=Distributed Chorus, `2`=Rotary Leslie, `3`=Stepped DFS, `4`=Stereo Mid/Side). On Master, immediately broadcasts a `SYNC_BEACON` over LoRa to update all follower nodes in real-time. Example: `m3` selects Stepped DFS mode. |
| **`c <node_idx> <dqs> <dfs>`** | **`<node_idx>`**: integer (`0` to `4` for nodes A-E)<br>**`<dqs>`**: integer (Dynamic Queue Shift / 0-360 degrees)<br>**`<dfs>`**: integer (Dynamic Frequency Shift / 0-2048 mHz) | Master | Configures the spatial parameters (DQS phase offset, DFS frequency shift) for a targeted node in the Master's configuration table. Example: `c 3 90 400` sets Node D to 90° DQS and 400 mHz DFS. |
| **`t <node_id> [file]`** | **`<node_id>`**: hex byte (`00` to `04`, or `FF` for broadcast)<br>**`[file]`**: string (filename path, or `"none"`) | Master | Transmits a LoRa `PLAY_TRIGGER` packet containing scheduled `playTime`, `filename`, and spatial `nodeConfigs` (volume, DQS, DFS, DSP mode).<br><br>• **Standard Mode:** e.g., `t FF /MUSIC/Tenderness.mp3` schedules all nodes to play synchronized.<br>• **Immediate Config Mode:** e.g., `t 3 none` transmits volume, DQS, DFS, and DSP mode parameters to Node D. Node D applies them **instantly** to any active playback without triggering a new file. |
| **`sched [subcommand]`** | • **`sched status`** / **`sched`**: Prints active schedule profiles, countdowns, and node busy status matrix.<br>• **`sched preset <name>`**: Activates pre-configured preset (`birds`, `prank`, `mix`, `spooky`, `off`).<br>• **`sched set <folder> <min_s> <max_s> <min_v> <max_v>`**: Custom schedule.<br>• **`sched stop`**: Disables all background schedules. | Master | Controls the automated background Audio Scheduler module on the Master node. Examples: `sched mix` activates concurrent Bird chirps + Prank clips; `sched set BIRDS 5 15 30 70` sets BIRDS schedule. |

---

## Recent Firmware & Performance Architectures

### 1. Decoupled Dual-Core CPU Partitioning
To prevent task starvation, latency jitters, and clock conflicts between high-bandwidth SPI transactions (LoRa) and intensive audio decoding, tasks are statically separated across the ESP32-S3's dual CPU cores:
*   **Core 0:** Runs the dedicated LoRa communications and NTP-style sequencer time synchronization task (`task_lora` at priority 5). Isolating this loop to Core 0 guarantees sub-10 ms scheduling margins for synchronization beacons.
*   **Core 1:** Runs the main thread, the high-frequency I2S DMA audio decoding and playback pipeline, user CLI commands, and the background UI button/LED loop (`task_buttons_leds` at priority 1).
*   *Spinlock Protection:* Shared hardware buses are serialized via `SpiLock` mutex guards to prevent cross-core radio/SPI collision crashes. Critical state variables shared between cores are declared as `volatile` to prevent register caching optimizations.

### 2. Non-Blocking Custom Logger
Native USB CDC console writing block-stalls the execution threads for up to 10–20 ms per call if no terminal host is reading the serial buffer, leading to severe audio stutter and synchronization dropouts. 
*   **Implementation:** Implemented an 8KB circular RAM ring buffer logger (`RingBufferLogger` which wraps the standard `Serial` prints).
*   **Non-Blocking Overflow Prevention:** Prints are pushed asynchronously to RAM. If a message block would overflow the remaining buffer space, it prepends a single `\n[OVF]\n` sequence and writes circular-style, overwriting only the oldest data.
*   **Flush Mechanism:** Flushing to the host is handled in the main loop on Core 1 only when a connection is actively detected (`(bool)::Serial`).
*   **Virtual Serial Port Bootup Latency:** Because the ESP32-S3 utilizes native USB CDC, the virtual COM port disappears on reset and must be re-enumerated by the host OS upon reboot. This host connection handshake introduces a latency of several hundred milliseconds to a few seconds, making it impossible to capture early bootup serial prints in real-time. By logging asynchronously to the circular RAM buffer first, early diagnostics (like initial filesystem mounts, sensor states, and hardware self-tests) are preserved and printed once the monitor connects.

### 3. Master Node Audio Scheduler Module
The Master node incorporates a high-level background Audio Scheduler module (`src/scheduler.h`, `src/scheduler.cpp`) to automate non-repeating spatial soundscapes:
*   **Category/Folder Randomization:** Targets specific filesystem folders (`BIRDS`, `PRANK`, `MUSIC`, `SPOOKY`).
*   **Parametric Bounding:** Randomizes trigger intervals (`periodMinSec`–`periodMaxSec`) and target volume percentages (`volumeMinPct`–`volumeMaxPct`).
*   **Conflict Prevention & Node Matrix:** Evaluates node online/busy state (`TimeSyncLoRa::isNodeBusy(id)` combining MP3 duration estimation and slave heartbeat status reporting). Candidate nodes that are actively playing are bypassed, preventing sound collisions on any speaker.
*   **Multi-Schedule Overlay:** Supports concurrent schedules (e.g. `mix` preset: background `BIRDS` + occasional `PRANK` humor clips) running independent timers.
*   **Topology Resiliency:** Automatically adapts execution logic whether 0, 1, or all 4 slaves are online.

---

## License

This project is licensed under the **GNU Affero General Public License Version 3 (AGPL-3.0)**. See the [LICENSE](LICENSE) file for the full text.
