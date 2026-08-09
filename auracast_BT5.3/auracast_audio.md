# Wireless DIY Multi-Speaker Design: Qualcomm Modules, Audio Codecs & Auracast Overview

This document provides a comprehensive technical guide to **Bluetooth Auracast** (LE Audio Broadcast), Bluetooth audio codec architectures, Qualcomm System-on-Chips (SoCs) supporting LE Audio, and sourcing DIY breakout modules with digital **I²S** audio output for custom wireless speaker and multi-room audio networks.

---

## 1. Understanding Auracast and BLE Audio Architecture

Auracast is a major paradigm shift in wireless audio transmission, introduced by the Bluetooth SIG as part of the **Bluetooth Low Energy (LE) Audio** specification.

Whereas Classic Bluetooth (BR/EDR) uses a point-to-point connection scheme (like a private phone call over A2DP), Auracast is a **connectionless broadcast protocol** (analogous to an FM radio station broadcasting to an unlimited number of receivers within range).

```
+------------------+         Broadcast Isochronous Stream (BIS)
| Auracast Source  | -------------------------------------------------> [ Speaker 1 Receiver ]
| (e.g. QCC3086 /  | -------------------------------------------------> [ Speaker 2 Receiver ]
|  QCC5181 Hub)    | -------------------------------------------------> [ Speaker 3 Receiver ]
+------------------+         (Unlimited Passive Receivers)
```

### Core Architecture Components

- **Isochronous Channels (ISOC):** Introduced in Bluetooth Core Specification 5.2, ISOC provides time-bounded data delivery mechanism at the Link Layer for time-sensitive data such as audio.
- **Broadcast Isochronous Streams (BIS):** The logical transport mechanism used by the broadaster to transmit one mono audio channel, or an interleaved stereo channel unidirectionally without individual receiver handshakes or acknowledgments.
- **Broadcast Isochronous Group (BIG):** A collection of one or more synchronized BIS. The default setup when usign BIGs is sending mono audio in every BIS, e.g. a 5.1 channel audio can be broadcasted in 6 BIS. The receiver can then select which BIS to listen to, and ignore the irrelevant ones to save power.
- **Public Broadcast Profile (PBP):** Defines the standard profile requirements for broadcasting and receiving public or private audio streams via Auracast, ensuring cross-vendor interoperability.
- **Broadcast Audio Scan Service (BASS):** A GATT-based service that enables an assistant device (like a smartphone app) to scan for broadcast sources and instruct a target receiver (like a wireless speaker or earbud) to sync to a specific BIG stream.

### Time Synchronization and Latency Mechanics

Multi-speaker wireless networks natively suffer from phase cancellation, comb filtering, and echo if receivers fall out of sync by even a few milliseconds. Auracast solves this natively at the hardware protocol level:

- **Microsecond Inter-Receiver Sync:** All receivers locked onto a BIG derive timing from a common deterministic Link Layer clock embedded in the broadcast header. Independent receivers maintain inter-speaker synchronization within **5 to 10 microseconds (µs)**.
- **Ultra-Low Latency:** End-to-end transport latency for LE Audio with LC3 is typically **20 ms to 45 ms** (compared to 150 ms–300 ms on Classic Bluetooth SBC/AAC).
- **Presentation Delay Buffer:** The transmitter includes a `Presentation Delay` parameter in the metadata. Receivers buffer incoming audio frames and trigger exact digital-to-analog conversion at the exact microsecond timestamp prescribed by the broadcaster, overcoming local jitter and processing variance.

### Bluetooth Version & Compatibility Requirements

| Bluetooth Core Spec | LE Audio ISOC Support | Mandatory Auracast Support? | Notes |
| :--- | :--- | :--- | :--- |
| **Bluetooth 5.0 / 5.1** | No | No | Classic Bluetooth (BR/EDR) only. Incompatible with Auracast. |
| **Bluetooth 5.2** | Primitive (ISOC introduced) | No | Optional feature. Most BT 5.2 chips only support LE Data or Unicast LE Audio. |
| **Bluetooth 5.3** | Full Support | No (Optional Profile) | Hardware supports BIS/BIG. Auracast requires PBP profile implementation. |
| **Bluetooth 5.4** | Full Support + Enhancements | No (Optional Profile) | Improved periodic advertising with responses (PAwR) and enhanced encryption. |

> [!WARNING]
> A product or DIY module labeled "Bluetooth 5.3" or "Bluetooth 5.4" does **NOT** automatically support Auracast. If the datasheet does not explicitly list **LE Audio**, **BIS (Broadcast Isochronous Streams)**, **PBP (Public Broadcast Profile)**, or **Auracast**, assume it is a standard Classic Bluetooth (A2DP) device.

---

## 1.5 Deep-Dive: Auracast & BLE Audio Protocol Architecture

Bluetooth LE Audio introduces a layered architecture combining connectionless Link-Layer isochronous streams with Periodic Advertising and GATT control services.

```
+----------------------------------------------------------------------------------+
|                      Application / Profiles Layer                                |
|    Public Broadcast Profile (PBP)  |  Basic Audio Profile (BAP)                  |
+----------------------------------------------------------------------------------+
|                      Control Services Layer (GATT)                               |
|  BASS (Scan) | PACS (Capabilities) | VCS (Volume) | VOCS (Offset) | AICS (Input) |
+----------------------------------------------------------------------------------+
|                      Transport & Advertising Layer                               |
|   Isochronous Adaptation Layer (ISOAL)  |  Periodic Advertising (PA / PAwR)      |
+----------------------------------------------------------------------------------+
|                      Link Layer Architecture                                     |
|   Broadcast Isochronous Group (BIG) --> Broadcast Isochronous Streams (BIS)      |
+----------------------------------------------------------------------------------+
```

### 1. Link-Layer Transport: BIG and BIS
- **Broadcast Isochronous Stream (BIS):** Unidirectional logical transport stream carrying LC3 compressed audio payload frames.
  - *Channel Content & Payload:* A single BIS payload **can** technically carry a single mono channel or an interleaved stereo pair (L+R). However, under standard LE Audio / Auracast profiles (BAP / PBP), the standard configuration is **1 Mono audio channel per BIS stream** (e.g. `BIS 1` = Left, `BIS 2` = Right). This allows individual sinks (like a left earbud or a single satellite speaker node) to only decode its assigned BIS stream, reducing radio power consumption and DSP processing overhead.
- **Broadcast Isochronous Group (BIG):** A group container synchronization wrapper that groups between **1 and 31 individual BIS streams**. All BIS streams within a BIG share the exact same deterministic Link-Layer time-base, guaranteeing phase-aligned, sub-10 µs inter-channel synchronization across all 31 streams.

### 2. Advertising Layer: Extended & Periodic Advertising (PA / PAwR)
Connectionless broadcast discovery operates via two distinct advertising mechanisms:
- **Extended Advertising (EA):** Broadcasts initial presence beacon on primary advertising channels (37, 38, 39) pointing receivers to secondary advertising channels.
- **Periodic Advertising (PA):** Transmits synchronized metadata trains at fixed intervals (every 7.5 ms to 4s). Contains **BIGInfo** (which defines encryption keys, sample rates, frame durations, and BIS transport schedules).
- **PAwR (Periodic Advertising with Responses - BT 5.4):** Allows receivers to send small control responses back during designated subevents without establishing full ACL connections.

### 3. GATT Control Services & Pre-Defined LE Audio Metadata Fields
Even in broadcast mode, control and configuration rely on standardized GATT services and LTV (Length-Type-Value) metadata structures.

#### Master LE Audio Metadata & Control Fields Table

| Service / Profile | Characteristic / Data Field | UUID / Type | Intended Data Direction | Pre-Defined Data Format | Practical Role in Multi-Speaker Setup |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Volume Offset (VOCS)** | **Audio Location** | `0x2B81` | **App/Hub $\leftrightarrow$ Sink** | 32-bit Bitfield | Assigns exact physical role (Bit 0: Front L, Bit 3: Sub 1, Bit 12: Top Front L, etc.) |
| **Volume Offset (VOCS)** | **Volume Offset State** | `0x2B80` | **Sink $\rightarrow$ App/Hub** (Notify) | Int16 (0.01 dB) | Reports individual speaker gain trim offset (-12.00 dB to +12.00 dB) |
| **Volume Offset (VOCS)** | **Audio Output Description**| `0x2B83` | **App/Hub $\leftrightarrow$ Sink** | UTF-8 String | Sets/reports human-readable label (e.g. "Ceiling Left Front", "Subwoofer 1") |
| **Volume Control (VCS)** | **Volume State** | `0x2B7D` | **Sink $\rightarrow$ App/Hub** (Notify) | Uint8 + Bool | Reports current master volume (0–255), mute state, & `Change Counter` |
| **Volume Control (VCS)** | **Volume Control Point**| `0x2B7E` | **App/Hub $\rightarrow$ Sink** (Write) | Opcode + Counter | Executes volume down, volume up, absolute set, mute, and unmute commands |
| **Media Control (MCS)** | **Media Control Point** | `0x2BA4` | **App/Client $\rightarrow$ Player** (Write) | Opcode Uint8 | Stream transport controls (Play, Pause, Fast Forward, Next, Stop) |
| **Media Control (MCS)** | **Track Title / Player Name** | `0x2B96` / `0x2B93` | **Player $\rightarrow$ App/Sink** (Notify) | UTF-8 String | Broadcasts song title or active DSP EQ Preset Name (e.g. "Movie Surround") |
| **Capabilities (PACS)** | **Sink Audio Locations** | `0x2B9D` | **Sink $\rightarrow$ Broadcaster** (Read)| 32-bit Bitfield | Sink advertises which physical speaker locations its hardware supports |
| **Capabilities (PACS)** | **PAC Records** | `0x2B99` | **Sink $\rightarrow$ Broadcaster** (Read)| LTV Structures | Sink exposes supported LC3 sample rates, bit depths, and frame durations |
| **BAP / Auracast Metadata**| **Streaming Audio Context**| LTV `0x02` | **Broadcaster $\rightarrow$ Sinks** (PA) | 16-bit Bitmask | Broadcasts audio category (Bit 1: Music, Bit 2: Voice, Bit 3: Game, Bit 6: Emergency) |
| **BAP / Auracast Metadata**| **Language** | LTV `0x03` | **Broadcaster $\rightarrow$ Sinks** (PA) | 3-byte ISO 639-1 | Audio language identifier (e.g., "eng", "ger", "swe") |
| **BAP / Auracast Metadata**| **Vendor-Specific LTV** | LTV `0xFF` | **Broadcaster $\rightarrow$ Sinks** (PA) | Custom Bytes | Broadcasts custom PEQ biquad coefficients, crossover point (Hz), or delay (µs) |

#### Volume Control Service Architecture: `Volume State` vs. `Volume Control Point`

Bluetooth LE Audio separates volume management into a **Status Readout** (`Volume State`) and a **Command Inbox** (`Volume Control Point`) to prevent race conditions in multi-controller systems:

```
[ Smartphone App / Master Controller ]
        |
        +--- (Read / Subscribe Notify) ---> Volume State (0x2B7D) [Sink -> Client]
        |
        +--- (Write Opcode + Counter) ----> Volume Control Point (0x2B7E) [Client -> Sink]
```

1. **`Volume State` (`0x2B7D` - Read / Notify):**
   - **Direction:** **Audio Sink Device $\rightarrow$ Smartphone App / Controller**
   - **Data Payload (3 Bytes):**
     - `Volume Setting` (1 byte, uint8): Absolute volume level (`0` = silence to `255` = maximum volume).
     - `Mute` (1 byte, uint8): Mute status (`0` = Unmuted, `1` = Muted).
     - `Change Counter` (1 byte, uint8): Incrementing counter (`0..255`) that ticks up by +1 whenever volume or mute state changes.

2. **`Volume Control Point` (`0x2B7E` - Write / Write Without Response):**
   - **Direction:** **Smartphone App / Controller $\rightarrow$ Audio Sink Device**
   - **Opcode Command Table:**

| Opcode | Command Action | Direction | Required Payload Structure | Intention |
| :--- | :--- | :--- | :--- | :--- |
| **`0x00`** | **Relative Volume Down** | Client $\rightarrow$ Sink | `[0x00, Change Counter]` | Decrements sink volume by 1 step |
| **`0x01`** | **Relative Volume Up** | Client $\rightarrow$ Sink | `[0x01, Change Counter]` | Increments sink volume by 1 step |
| **`0x02`** | **Unmute** | Client $\rightarrow$ Sink | `[0x02, Change Counter]` | Restores audio playback |
| **`0x03`** | **Mute** | Client $\rightarrow$ Sink | `[0x03, Change Counter]` | Mutes audio playback |
| **`0x04`** | **Set Absolute Volume** | Client $\rightarrow$ Sink | `[0x04, Change Counter, Target Vol (0..255)]` | Sets exact master volume level |
| **`0x05`** | **Unmute & Set Absolute** | Client $\rightarrow$ Sink | `[0x05, Change Counter, Target Vol]` | Unmutes and sets absolute volume |
| **`0x06`** | **Mute & Set Absolute** | Client $\rightarrow$ Sink | `[0x06, Change Counter, Target Vol]` | Mutes and sets absolute volume |

3. **Intention of the `Change Counter` Guard:**
   - Every opcode command sent to `Volume Control Point` **must include the sink's latest `Change Counter`**.
   - If a client issues a command based on an outdated counter (e.g. another controller modified the volume in the millisecond before), the sink **rejects the write** with error code `0x80 (Invalid Change Counter)`.
   - This ensures atomic synchronization across multiple control devices (e.g. app + physical knob) without overwriting out-of-order changes.

### 4. Case Study: 4.2 Wireless Multi-Speaker Setup (DSP & Continuous Control Topology)

For a **4.2 speaker setup** (4 satellite top speakers + 2 subwoofers), two primary audio routing and control architectures exist:

#### Architecture A: Stereo Broadcast + Distributed Local Node DSP (Low RF Overhead)
- **Audio Stream:** Broadcaster streams **1 BIG containing 2 BIS channels** (BIS 1 = Left, BIS 2 = Right).
- **Node Audio Routing:**
  - *Tops 1 & 2 (Left Front / Left Rear):* Lock to `BIS 1`. Local node DSP applies high-pass filter (>80 Hz), parametric EQ, and speaker alignment delay.
  - *Tops 3 & 4 (Right Front / Right Rear):* Lock to `BIS 2`. Local node DSP applies high-pass filter (>80 Hz) and parametric EQ.
  - *Subs 5 & 6 (Sub Left / Sub Right):* Lock to `BIS 1` & `BIS 2`. Local node DSP sums Left + Right to mono, applies low-pass filter (<80 Hz), sub-bass EQ, and room correction delay.
- **Continuous Control Options during Playback:**
  1. **VOCS / VCS (GATT):** Smartphone controller app connects to each node via GATT ACL link to adjust global volume (VCS) or channel gain offsets (VOCS).
  2. **PA Metadata Injection:** Broadcaster injects dynamic volume/EQ metadata into Periodic Advertising packets; sinks read PA metadata in real-time during playback to apply gain/filter coefficient updates.
  3. **Out-of-Band (OOB) Dual-Radio (ESP32-S3 ESP-NOW / Wi-Fi):** Microcontrollers run concurrent Wi-Fi / ESP-NOW mesh alongside Auracast audio to transmit ultra-low-latency (<5 ms) biquad PEQ coefficients, trim, and delay adjustments continuously.

#### Architecture B: Centralized Source DSP + Multi-BIS Broadcast
- **Audio Stream:** Central broadcaster applies all 4.2 crossover filters and delay alignment at the source hub, transmitting **1 BIG containing 6 discrete BIS channels** (BIS 1..4 = Tops, BIS 5..6 = Subs).
- **Node Audio Routing:** Each sink locks strictly to its assigned BIS channel index; no local node DSP is needed.
- **Continuous Control:** Volume and DSP settings are updated continuously at the master broadcaster hub before LC3 encoding.

---

## 2. Bluetooth Audio Codecs Comparison Matrix

Bluetooth audio relies on lossy and lossless audio codecs. Auracast specifically mandates the **LC3** codec for universal broadcast interoperability.

### Codec Comparison Table

| Codec Name | Developer / Standard | Architecture | Max Bitrate | Max Sample Rate / Bit Depth | Latency | Auracast Broadcast Relevant? |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **LC3** | Bluetooth SIG / Fraunhofer IIS | LE Audio | 16–345 kbps | 48 kHz / 32-bit | 20–30 ms | **MANDATORY** (Core Auracast Standard) |
| **LC3plus** | ETSI (TS 103 634) / Fraunhofer | LE Audio / Classic | Up to 500+ kbps | 96 kHz / 24-bit (Hi-Res) | 5–10 ms | **Optional** (Vendor-specific LE Extension) |
| **aptX Lite** | Qualcomm | LE Audio | ~96 kbps | 48 kHz / 16-bit | ~20 ms | **Optional** (Qualcomm LE Broadcast) |
| **SBC** | Bluetooth SIG | Classic (A2DP) | 328 kbps | 48 kHz / 16-bit | 100–250 ms | **Incompatible** (Classic Unicast Only) |
| **AAC** | Dolby / MPEG | Classic (A2DP) | 256–320 kbps | 44.1 kHz / 16-bit | 120–200 ms | **Incompatible** (Classic Unicast Only) |
| **aptX** | Qualcomm | Classic (A2DP) | 352 kbps | 44.1 kHz / 16-bit | 120–150 ms | **Incompatible** (Classic Unicast Only) |
| **aptX LL** | Qualcomm | Classic (A2DP) | 352 kbps | 44.1 kHz / 16-bit | <40 ms | **Incompatible** (Deprecated Classic) |
| **aptX HD** | Qualcomm | Classic (A2DP) | 576 kbps | 48 kHz / 24-bit | 150–200 ms | **Incompatible** (Classic Unicast Only) |
| **aptX Adaptive** | Qualcomm | Classic (A2DP) | 279–860 kbps | 96 kHz / 24-bit | 50–80 ms | **Incompatible** (Classic Unicast Only) |
| **aptX Lossless** | Qualcomm (Snapdragon Sound) | Classic (A2DP) | 1.1–1.2 Mbps | 44.1 kHz / 16-bit (Bit-Exact) | 80–100 ms | **Incompatible** (Classic Unicast Only) |
| **LDAC** | Sony | Classic (A2DP) | 990 kbps | 96 kHz / 24-bit | 150–200 ms | **Incompatible** (Classic Unicast Only) |
| **LHDC / LLAC** | Savitech | Classic (A2DP) | 900 kbps | 96 kHz / 24-bit | 30–80 ms | **Incompatible** (Classic Unicast Only) |

### Key Codec Insights for Auracast DIY Projects

1. **LC3 (Low Complexity Communication Codec):**
   - The mandatory standard for Bluetooth LE Audio and Auracast.
   - Provides superior subjective audio quality at **half the bitrate** of legacy SBC (e.g., 160 kbps LC3 outperforms 328 kbps SBC).
   - Supported natively by modern operating systems (Android 13+, Windows 11 22H2+, iOS 18+).
2. **Classic High-Resolution Audio Codecs (LDAC, aptX HD, aptX Lossless):**
   - Do Not Work in Auracast!
   - LDAC, aptX HD, and aptX Lossless rely on Classic A2DP point-to-point packet acknowledgment and retransmission protocols (ARQ).
   - Broadcast Isochronous Streams (BIS) are connectionless; receivers cannot transmit acknowledgment (ACK/NACK) packets back to the source. Therefore, Auracast networks strictly execute using LC3 or specialized LE broadcast frame structures.

<!-- <img src="./images/codec_table.png" width=400> -->

---

## 3. Major Auracast SoCs & Chipset Matrix

Qualcomm's **QCC51xx / QCC30xx** family, Nordic Semiconductor's **nRF5340**, and Espressif's latest RISC-V SoCs (**ESP32-C6, ESP32-H2, ESP32-H4**) form the primary hardware options for Bluetooth LE Audio and Auracast implementations.

### Detailed SoC Comparison Matrix

| Chip Model | Vendor / Tier | BT Version | LE Audio / Auracast | Core Architecture | Audio Codecs & Capabilities | Hardware Digital Interfaces | Target Application & Developer Model |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **QCC5181** | Qualcomm Premium | 5.4 (Dual-Mode) | **Yes** (BIS/BIG) | Dual 240 MHz Kalimba DSP | LC3, aptX Lossless (24-bit/96kHz), LDAC | I²S (Master/Slave), TDM, SPDIF, USB | High-End Speakers, Commercial Receivers (AT / ADK) |
| **QCC5171** | Qualcomm Premium | 5.3 (Dual-Mode) | **Yes** (BIS/BIG) | Dual 240 MHz Kalimba DSP | LC3, aptX Lossless, aptX HD | I²S, TDM, SPDIF, USB | Premium Headsets & Receiver Boards |
| **QCC3095** | Qualcomm Mid-Next| 5.4 | **Yes** (BIS/BIG) | Single 240 MHz Kalimba | LC3, aptX Lossless (24-bit/48kHz) | I²S, SPDIF, USB | High-Quality Receiver Modules & DACs |
| **QCC3086** | Qualcomm Broadcaster| 5.4 | **Yes** (BIS Broadcaster)| Single 240 MHz Kalimba | LC3, aptX Adaptive | I²S, USB Audio | USB-C Transmitters & Broadcast Hubs |
| **QCC3083 / 3084**| Qualcomm Mid-Tier | 5.4 | **Yes** (BIS Transceiver)| Single 240 MHz Kalimba | LC3, aptX Lossless (16-bit) | I²S, PCM, SPDIF | Mid-Tier Transceivers (FSC-BT1038A/B, BTM384) |
| **nRF5340** | Nordic Dual-Core | 5.4 / 5.3 | **Yes** (BIS/BIG Native) | Dual Arm Cortex-M33 (128MHz App + 64MHz Radio)| LC3 (Open-source Zephyr / Software Codec) | I²S (Master/Slave), PDM, USB 2.0, QSPI | **Open-Source C/C++ Dev** (Zephyr RTOS, nRF Connect SDK) |
| **ESP32-C6** | **Espressif RISC-V**| **5.3 (LE Only)** + **Wi-Fi 6** | **Yes** (BIS/BIG in ESP-IDF v5.1+)| 160 MHz RISC-V + 20 MHz LP RISC-V | LC3 (Software `esp_lc3` in ESP-IDF) | **1x Hardware I²S** (Master/Slave), SDIO, SPI | **Wi-Fi 6 + Auracast Node** (ESP-IDF C/C++, Requires Ext DAC) |
| **ESP32-H2** | **Espressif Low-Power**| **5.3 (LE Only)** + 802.15.4 | **Yes** (BIS/BIG in ESP-IDF) | 96 MHz RISC-V Single Core | LC3 (Software `esp_lc3` in ESP-IDF) | **1x Hardware I²S** (Master/Slave), USB, SPI | **Ultra-Low Cost Auracast Node** (ESP-IDF, Requires Ext DAC) |
| **ESP32-H4** | **Espressif Next-Gen**| **5.4 (LE Only)** + PAwR | **Yes** (BIS/BIG Native) | Dual RISC-V Cores | LC3 (Software `esp_lc3` in ESP-IDF) | **1x Hardware I²S** (Master/Slave), QSPI, SPI | **Next-Gen BT 5.4 LE Audio** (ESP-IDF, Requires Ext DAC) |
| **ESP32-S3** | Espressif Mainstream| 5.0 (LE Data Only) | **NO (Lacks HW ISOC/BIS)**| Dual 240 MHz Xtensa LX7 | SBC/AAC (No Native LC3/BIS) | 2x Hardware I²S, USB, SDIO | **Master Hub Controller** (Requires Ext BT Module for Auracast) |
| **QCC5125** | Qualcomm Legacy | 5.1 | **NO** (Classic Only) | Dual 120 MHz Kalimba | aptX HD, AAC, SBC (No LC3) | I²S, SPDIF | **AVOID** for Auracast (Classic Only) |
| **QCC3034 / 3031**| Qualcomm Legacy | 5.0 / 5.1 | **NO** (Proprietary) | Single 120 MHz Kalimba | Proprietary Broadcast Audio | I²S, Analog, SPDIF | **AVOID** for Auracast (Incompatible Broadcast) |
| **QCC3021** | Qualcomm Legacy | 5.0 | **NO** (Classic Only) | Single 120 MHz Kalimba | SBC, AAC | I²S, Analog | **AVOID** for Auracast (Classic Only) |

### Chip Family Breakdown

#### Premium Tier (Qualcomm QCC5181 / QCC5171)
- **QCC5181:** The gold standard for DIY active speakers and broadcast transmitters. Features dual 240 MHz Kalimba DSPs, dedicated hardware cryptographic engine, native Bluetooth 5.4 LE Audio, and direct **I²S / TDM / S/PDIF** routing. Supports up to 24-bit/96kHz audio processing and Snapdragon Sound.
- **QCC5171:** Previous generation premium SoC. Supports full LE Audio/Auracast and high-resolution codecs. Commonly found on ready-made decoder breakout boards.

#### Mid-Tier Broadcasters & Transceivers (Qualcomm QCC3086 / QCC3083 / QCC3084 / QCC3095)
- **QCC3086:** Specifically configured by Qualcomm as a dedicated **Broadcast Hub Transmitter**. Powers USB-C Auracast transmitter dongles.
- **QCC3083 / QCC3084:** Mid-tier Bluetooth 5.4 SoCs supporting full LE Audio and BIS transceiving. **QCC3083** features 1-mic noise reduction (powering the Feasycom FSC-BT1038A), while **QCC3084** supports 2-mic noise cancellation / ANC (powering FSC-BT1038B and Sky Jiarun BTM384). Both expose hardware I²S and S/PDIF interfaces.
- **QCC3095:** Bridges mid-tier and premium tiers. Offers an upgraded 240 MHz Kalimba DSP with lower DAC noise floor, supporting up to 24-bit/48kHz audio.

#### Nordic Semiconductor nRF5340 & Open-Source Ecosystem
- **Dual-Core Architecture:** Integrates a **128 MHz Arm Cortex-M33 Application Core** (1MB Flash, 512KB RAM, DSP/FPU instructions) and a **64 MHz Arm Cortex-M33 Network Core** (256KB Flash, 64KB RAM) dedicated strictly to ultra-low-power 2.4 GHz radio processing.
- **nRF Connect SDK for Audio (Zephyr RTOS):** Nordic provides a fully **open-source C/C++ LE Audio codebase (`nrf5340_audio`)** built on Zephyr RTOS. Developers have 100% control over the entire LC3 encoding/decoding pipeline, BIG/BIS channel scheduling, and GATT profiles (VCS, VOCS, BASS, PBP) without needing Qualcomm NDAs or expensive ADK tools.
- **Hardware Peripherals:** Exposes hardware I²S (Master/Slave mode), PDM (digital mic input), USB 2.0 full-speed, QSPI, and high-speed SPI/UART. Requires an external audio DAC (e.g., Cirrus Logic CS47L63 or PCM5102A) as it does not integrate an analog power DAC onboard.

- [Local Espressif ESP32 Bluetooth 5.1+ & LE Audio Specification](espressif_esp32_ble_audio.md)

### SoC Architecture & CPU ALU Technical Comparison

| Architectural Metric | Qualcomm QCC5181 (FSC-BT1058) | Nordic Semiconductor nRF5340 | Espressif ESP32-C6 / ESP32-H2 | Espressif ESP32-S3 |
| :--- | :--- | :--- | :--- | :--- |
| **CPU Architecture** | Dual 240 MHz Kalimba 32-bit DSPs + 32/80 MHz App Core | Dual Arm Cortex-M33 (128MHz App + 64MHz Net Core) | 160 MHz / 96 MHz 32-bit RISC-V (RV32IMAC) | Dual 240 MHz 32-bit Xtensa LX7 |
| **CPU Bit Length** | **32-bit** (64-bit Accumulators) | **32-bit** | **32-bit** | **32-bit** |
| **Hardware FPU (Floating-Point)**| **YES** (Hardware Floating-Point & Fixed-Point DSP SIMD) | **YES** (Hardware Single-Precision FPU - FPv5-SP) | **NO** (Software `soft-fp`; Fixed-Point Integer ALU) | **YES** (Hardware Single-Precision FPU) |
| **DSP Instruction Extensions** | Kalimba SIMD Audio Engine, Dual MAC per cycle | Armv8-M DSP extension (Single-cycle 32-bit MAC, SIMD)| RISC-V 'M' Extension (32-bit Hardware Multiplier) | Xtensa 128-bit Vector SIMD instructions |
| **Development Environment** | Pre-programmed UART AT Command Stack | Open-Source Zephyr RTOS (C/C++) | **ESP-IDF (FreeRTOS, C/C++)** | **ESP-IDF (FreeRTOS, C/C++)** |
| **Bluetooth Version** | Bluetooth 5.4 Dual-Mode | Bluetooth 5.4 / 5.3 LE | **Bluetooth 5.3 LE Only** | Bluetooth 5.0 (LE Data Only) |
| **Isochronous Channels (ISOC/BIS)**| **Hardware BIS/BIG** | **Hardware BIS/BIG** | **Hardware BIS/BIG (ESP-IDF v5.1+)** | **NO (Lacks HW ISOC)** |
| **Wi-Fi Capabilities** | None | None | **ESP32-C6 includes Wi-Fi 6 (802.11ax)** | Wi-Fi 4 (802.11b/g/n) |
| **LC3 Codec Processing** | Hardware Kalimba DSP | Open-source Zephyr Software Codec | **Software `esp_lc3` (Fixed-point integer)** | Software LC3 / Host MCU |
| **Audiophile Codecs** | **aptX Lossless (24-bit/96kHz)**, LDAC | LC3 Only | LC3 Only | SBC, AAC |
| **Onboard Analog DAC** | **YES (Stereo 104 dB HQDAC)** | **NO** (Requires Ext I²S DAC) | **NO** (Requires Ext I²S DAC) | **NO** (Requires Ext I²S DAC) |
| **Required Audio Interface** | 24-bit I²S (1 In, 3 Out), TDM, SPDIF | Hardware I²S, PDM, USB | **1x Hardware I²S Interface** | 2x Hardware I²S Interfaces |
| **Approximate Chip / Module Cost** | ~13 EUR (Module) | ~8–15 EUR (Module) | **~$2.00 – $4.00 USD (Dev Board!)** | ~$3.50 USD (Dev Board) |


---

#### Legacy Chips to Avoid for Auracast (QCC3021 / QCC3031 / QCC3034 / QCC5125)
- **QCC3021 & QCC3034:** Bluetooth 5.0 / 5.1 Classic SoCs. They do not support LE Audio or Isochronous Channels (ISOC) and are restricted strictly to standard 1-to-1 Classic Bluetooth (A2DP).
- **QCC3031:** Supports Bluetooth 5.0 and an old, proprietary Qualcomm feature called *"Qualcomm Broadcast Audio"*. This is **completely incompatible** with modern, open-standard Bluetooth SIG **Auracast** (which requires Bluetooth 5.2+ LE Audio with BIS/PBP and LC3 codec). Devices built with QCC3031 cannot receive or stream Auracast broadcasts.

---

## 4. DIY Qualcomm Modules with I²S Output (AliExpress & Amazon)

For DIY hardware builders, sourcing bare-bones castellated modules or breakout boards that break out the **I²S digital audio lines (MCLK, BCLK, LRCK, DOUT)** is essential for connecting to downstream DSPs (e.g., ADAU1701, ESP32-S3) or DACs (e.g., PCM5102A, ES9023, CS4344).

```
+------------------------+                     +------------------------+
| Qualcomm QCC5181 Board |  -- I2S_BCLK ---->  |   External I2S DAC /   |
| (e.g. SJR-BTM581)      |  -- I2S_LRCK ---->  |   ESP32-S3 / DSP       |
|                        |  -- I2S_DOUT ---->  |   (PCM5102A / ADAU1701)|
|                        |  -- I2S_MCLK ---->  |                        |
+------------------------+                     +------------------------+
```

### Top DIY Qualcomm Modules with I²S


#### 1. Feasycom modules
* **FSC-BT1038A (QCC3083)**
  - [FSC-BT1038A](https://www.feasycom.com/product/fsc-bt1038a/)
  - [Alibaba FSC-BT1038A](https://www.alibaba.com/product-detail/Feasycom-FSC-BT1038A-Qualcomm-QCC3083-High_1600988743545.html)
  - [Feasystore FSC-BT1038A](https://www.feasystore.com/product/fsc-bt1038a/)
  - [Documentation](https://document.feasycom.com/docs/audio/BT1038_EN/latest/)
  - **Form Factor:** Industrial-grade castellated Bluetooth module.
  - **Digital Audio Interfaces:** I²S output, I²S input, PCM, USB.
  - **Features:** - Bluetooth 5.4 dual-mode audio receiver module
  - ~9 EUR

* **Feasycom FSC-BT1038B (Qualcomm QCC3084)** / SJR-BTM384
  - [FSC-BT1038B](https://www.feasycom.com/product/fsc-bt1038b/)
  - [Feasystore FSC-BT1038B](https://www.feasystore.com/product/fsc-bt1038b/)
  - **Form Factor:** Compact castellated surface-mount module / DIP adapter.
  - **Digital Audio Interfaces:** Hardware I²S (BCLK, LRCK, DATA, MCLK), PCM, S/PDIF.
  - **Features:** Bluetooth 5.4, LE Audio / Auracast support, low power consumption. Excellent choice   for compact multi-room receiver nodes.
  - ~10 EUR

<img src="./images/FSC_BT1038_1.webp" height="200"> <img src="./images/FSC_BT1038_3.webp" height="200"> 

* **FSC-BT1058 (QCC5181)**
  - [Feasycom FSC-BT1058](https://www.feasycom.com/product/fsc-bt1058/)
  - [Feasystore FSC-BT1058](https://www.feasystore.com/product/fsc-bt1058/)
  - [Alibaba FSC-BT1058](https://www.alibaba.com/product-detail/Feasycom-FSC-BT1058-Qualcomm-QCC5181-Bluetooth_1601272259871.html)
  - [Documentation](https://document.feasycom.com/docs/audio/BT1058_EN/latest/)
  - [User Guide](https://document.feasycom.com/docs/fsc-audio/EN/latest/bt1058/index.html)
  - [Local FSC-BT1058 Hardware & Comms Specification](fsc_bt1058.md)
  - **Form Factor:** Industrial-grade castellated Bluetooth module.
  - **Digital Audio Interfaces:** I²S output, I²S input, PCM, USB.
  - **Features:** Full Auracast broadcast & receiver stack, transparent AT command control via UART,   custom antenna options (IPEX connector or PCB antenna).
  - ~13 EUR

<img src="./images/FSC-BT1058.webp" height="200"> <img src="./images/FSC-BT1058_size.webp" height="200">

### Feasycom Technical Comparison Table: FSC-BT1058 vs. FSC-BT1038A vs. FSC-BT1038B

| Feature / Parameter | Feasycom FSC-BT1058 | Feasycom FSC-BT1038A | Feasycom FSC-BT1038B |
| :--- | :--- | :--- | :--- |
| **Base Qualcomm SoC** | **QCC5181** (Premium Tier) | **QCC3083** (Mid-Tier) | **QCC3084** (Mid-Tier) |
| **Bluetooth Core Version** | **Bluetooth 5.4 Dual-Mode** | **Bluetooth 5.4 Dual-Mode** | **Bluetooth 5.4 Dual-Mode** |
| **Auracast / LE Audio Support**| **Yes** (BIS Broadcaster & Receiver) | **Yes** (BIS Broadcaster & Receiver) | **Yes** (BIS Broadcaster & Receiver) |
| **DSP Core Architecture** | **Dual 240 MHz Kalimba DSPs** | **Single 240 MHz Kalimba DSP** | **Single 240 MHz Kalimba DSP** |
| **Developer Processor** | **32/80 MHz Core** | **32/80 MHz Core** | **32/80 MHz Core** |
| **aptX Lossless Capability** | **24-bit / 96 kHz** (Audiophile Grade) | **16-bit / 44.1 kHz** (CD Quality) | **16-bit / 44.1 kHz** (CD Quality) |
| **Supported Audio Codecs** | LC3, LC3plus, aptX, aptX HD, aptX Adaptive, aptX Lossless, LDAC, SBC, AAC | LC3, aptX, aptX HD, aptX Adaptive, aptX Lossless, SBC, AAC | LC3, aptX, aptX HD, aptX Adaptive, aptX Lossless, SBC, AAC |
| **Noise Cancellation / ANC** | 1/2-mic cVc + **Hybrid/FF/FB Active Noise Cancellation (ANC)** | 1-mic cVc Noise Reduction (No ANC) | 1/2-mic cVc + **Active Noise Cancellation (ANC)** |
| **I²S / PCM Interfaces** | **24-bit I²S (1 In, 3 Out channels up to 384 kHz)** + 8-slot TDM | 24-bit I²S (1 In, 1 Out channel) + PCM | 24-bit I²S (1 In, 1 Out channel) + PCM |
| **S/PDIF Interfaces** | **2 Instances** (Input/Output Configurable) | 1 Instance | 1 Instance |
| **Audio MCLK Output** | **Yes (Programmable MPLL)** | Yes | Yes |
| **Analog Audio Subsystem** | Stereo 24-bit HQADC, Stereo HQDAC | Stereo Line-In, Stereo Line-Out DAC | Stereo Line-In, Stereo Line-Out DAC |
| **Castellated Pad Count** | **52 Pads** (1.0mm Pitch) | 52 Pads / Compact SMT | 52 Pads / Compact SMT |
| **Module Dimensions** | **13mm x 26.9mm x 2.2mm** | 13mm x 26.9mm x 2.2mm | 13mm x 26.9mm x 2.2mm |
| **Mandatory Power Control Pin**| **`SYS_CTRL` (Pin 34 - HIGH pulse required)** | `SYS_CTRL` (Pin 34) | `SYS_CTRL` (Pin 34) |
| **Host MCU UART Control** | **Full AT Command Set (VCS, VOCS, BASS, LEAUDIO)** | **Full AT Command Set** | **Full AT Command Set** |
| **Approximate Unit Price** | **~13 EUR** | **~9 EUR** | **~10 EUR** |
| **Recommended System Role** | **Master Hub Transmitter / Audiophile Sub/Sat Receiver** | **Budget Satellite Receiver Nodes** | **Compact Receiver Nodes / ANC Headphones** |

#### 2. Nordic Semiconductor nRF5340 Hardware & Dev Modules

* **Nordic NRF5340-AUDIO-DK (Official LE Audio Development Kit)**
  - [Nordic NRF5340-AUDIO-DK Overview](https://www.nordicsemi.com/Products/Development-hardware/nRF5340-Audio-DK)
  - [nRF Connect SDK LE Audio Documentation](https://developer.nordicsemi.com/nRF_Connect_SDK/doc/latest/nrf/applications/nrf5340_audio/README.html)
  - **Hardware Features:** Integrated nRF5340 dual-core SoC, Cirrus Logic CS47L63 Smart Codec, USB Audio, onboard analog line in/out, digital PDM microphones, Li-Po battery charging circuit, and SEGGER J-Link onboard debugger.
  - **Software Ecosystem:** Open-source Zephyr RTOS codebase (`nrf5340_audio` application) providing complete developer control over LC3 audio frame encoding/decoding, microsecond-synced BIG/BIS broadcasting, and LE Audio GATT services (PBP, BASS, VCS, VOCS).
  - ~170 EUR

* **Low-Cost AliExpress / MinewSemi nRF5340 Dev Modules**
  - [AliExpress nRF5340 Core Module / Dev Board](https://www.aliexpress.com/item/1005006107850570.html)
  - [MinewSemi MS45SF1 nRF5340 Module](https://www.minewsemi.com/product/ms45sf1.html)
  - **Form Factor:** Compact castellated SMT breakout module / dev board.
  - **Digital Interfaces:** Hardware I²S (`SCK`, `LRCK`, `SDOUT`, `SDIN`, `MCK`), SWD Debug, USB 2.0, UART, QSPI.
  - **Features:** Ultra-low-cost entryway into open-source Zephyr LE Audio / Auracast development. Requires an external I²S DAC (e.g. PCM5102A board) for analog audio output.
  - ~8 to 15 EUR

#### 3. Espressif ESP32-C6 & ESP32-H2 Development Boards

* **ESP32-C6-DevKitC-1 (Wi-Fi 6 + Bluetooth 5.3 LE Audio)**
  - [Espressif ESP32-C6 Overview](https://www.espressif.com/en/products/socs/esp32-c6)
  - [ESP-IDF LE Audio Components](https://components.espressif.com/components/espressif/esp_lc3)
  - **Form Factor:** Standard 2.54 mm DIP breadboard development board.
  - **Digital Audio Interface:** **1x Hardware I²S Interface** (`GPIO19` BCLK, `GPIO20` WS, `GPIO21` DOUT/DIN). Must be wired to an external I²S DAC (e.g., PCM5102A board ~2 EUR) or I²S Class-D amp (MAX98357A ~2 EUR) to function as an audio slave/receiver/sink.
  - **Features:** Allows developers to re-use their existing ESP-IDF / FreeRTOS toolchains and C/C++ codebase while adding native Bluetooth 5.3 LE Audio / Auracast support.
  - ~$4.00 USD

* **ESP32-H2-DevKitM-1 (Ultra-Low Power Bluetooth 5.3 LE Audio)**
  - [Espressif ESP32-H2 Overview](https://www.espressif.com/en/products/socs/esp32-h2)
  - **Form Factor:** Compact 2.54 mm DIP development board.
  - **Digital Audio Interface:** **1x Hardware I²S Interface**. Connects to an external I²S DAC / Amplifier.
  - **Features:** Lowest cost native Auracast receiver node option.
  - ~$3.00 USD (Widely available)

* **ESP32-H4-DevKitC-1 (Next-Gen Bluetooth 5.4 LE Audio & PAwR)**
  - [Espressif ESP32-H4 Announcement](https://www.espressif.com/en/news/ESP32-H4)
  - **Hardware Features:** Dual-core 96 MHz RISC-V SoC, 320 KB SRAM, Bluetooth 5.4 LE Audio, PAwR, AoA/AoD Direction Finding, **1x Hardware I²S Interface**, USB-OTG.
  - **Availability Status (2026):** The ESP32-H4 and its official development board **`ESP32-H4-DevKitC-1`** are currently in the **engineering sampling phase** (available upon request directly via Espressif sales and select primary distributors).
  - **Prototyping Recommendation:** Because ESP-IDF uses identical LE Audio API drivers (`esp_lc3`, NimBLE/Bluedroid ISOC channels, and I²S drivers) across all RISC-V chips, code written on the widely available **`ESP32-C6-DevKitC-1`** or **`ESP32-H2-DevKitM-1`** is **100% forward-compatible** with the ESP32-H4 once general distributor stock arrives!

---

#### 4. QCC5181/QCC3095 Bluetooth Digital Interface Module
 - [QCC5181/QCC3095 Bluetooth Digital Interface Module](https://www.aliexpress.com/item/1005009728699981.html)
 - [ABKQ-QCC5181/QCC3095 Bluetooth Digital Interface](https://www.aliexpress.com/item/1005012526768486.html)
 - ~21 EUR (QCC3095)
 - ~35 EUR (QCC5181)
 - I2S output through 2.54 mm pin headers
 
 <img src="./images/QCC5181_QCC3095_module.avif" height=200>


#### 4. "Fever-grade" JCZY-QHD384 (Qualcomm QCC3084)
- [JCZY-QHD384](https://www.aliexpress.com/item/1005097903844607.html)
- [QCC3084 PCM5102 Lossless Decoder](https://www.aliexpress.com/item/1005009959523131.html)
- On-board DAC.
- Analog in, analog out. No digital output!?
- ~50 EUR

<img src="./images/JCZY-QHD384.png" height=200>

#### 5: QCC3084 + PCM5102A decode board
- AVOID the QCC5124/ QCC5125 variants (not BT5.2/Auracast)
- [QCC3084 + PCM5102A decode board](https://www.aliexpress.com/item/1005012178945789.html)
- [QCC3084 Bluetooth 5.1 +PCM5102A DAC Decode I2S USB Sound Card](https://www.aliexpress.com/item/1005008744634591.html)
- ~20 EUR

<img src="./images/QCC3084_PCM5102A_card1.avif" height=200> 
<img src="./images/QCC3084_PCM5102A_card2.avif" height=200>

#### 6. Nvarcher QCC5181 Bluetooth 5.4 LDAC Module
- [Nvarcher QCC5181 Bluetooth 5.4 LDAC Module](https://www.aliexpress.com/item/1005012764663059.html)
- ~40 EUR
- BT-antenna
- I2S output

<img src="./images/Nvarcher_QCC5181.png" height=200>

#### 7. QCC3084 Bluetooth 5.4 Receiver USB Card
- [QCC3084 Bluetooth 5.4 Receiver USB Card](https://www.aliexpress.com/item/1005008496015699.html)
- I2S output
- ~28 EUR

<img src="./images/QCC3084_receiver1.avif" height=200>  
<img src="./images/QCC3084_receiver2.avif" height=200>

#### 8. SJR-BTM581 (Qualcomm QCC5181)
- **Form Factor:** Castellated 20-pin SMT module or mounted on DIP breakout board.
- **Digital Audio Interfaces:** Exposed I²S (Master/Slave mode), S/PDIF digital output, USB Audio input.
- **Features:** Bluetooth 5.4, LE Audio / Auracast BIS receiver & transmitter, aptX Lossless, dual 240 MHz Kalimba DSP.
- **Sourcing:** Available on **AliExpress** (search: `QCC5181 I2S module` or `BTM581 Bluetooth board`).
  - ~25 EUR

<img src="./images/SJR-BTM581.avif" height="200">

#### 9: WONDOM / Sure Electronics BEB Series (QCC5171 / QCC5181 Receiver Boards)
- [WONDOM AA-AB41163](https://www.audiophonics.fr/en/bluetooth-modules-wireless-reception/wondom-aa-ab41163-beb1-p-19277.html)
- [Qcc5171 ldac lossless wireless audio receiver-beb1](https://www.aliexpress.com/item/1005012261465683.html)
- **Form Factor:** Fully assembled PCB with 3.3V LDO, USB-C power, 3.5mm AUX, and exposed pin headers for I²S/SPDIF.
- **Digital Audio Interfaces:** 5-pin I²S Header (GND, 3.3V, MCLK, BCLK, LRCK, DATA).
- **Sourcing:** Available on **Amazon**, **eBay**, and **WONDOM store** (search: `WONDOM QCC5171` or `BEB Bluetooth Audio Board`).
  - ~39 EUR

<img src="./images/wondom-aa-ab41163-beb1.jpg" height="200">

#### 10. Commercial USB-C Auracast Broadcaster Dongles (QCC3086 / QCC3084)
- **Form Factor:** Plug-and-play USB dongle with audio transmitter firmware.
- **Functionality:** Acts as the Auracast Broadcaster (hub). Plugs into PC, smartphone, or TV to stream LC3 audio over Auracast.
- **Sourcing:** Available on **Amazon** and **AliExpress** (search: `Auracast USB Transmitter` or `QCC3086 Dongle`).

<img src="./images/BT53_dongle.avif" height=200>

#### 11. Sure / WONDOM AA-AB41159 BEA1 Bluetooth 5.3 Receiver
- [AA-AB41159](https://store.sure-electronics.com/product/796)
- QCC5171
- ~30 EUR
- Receiver, Analog RCA, coaxial, optical out.

<img src="./images/AA-AB41159.jpg" height=200>

#### 12. Sure / WONDOM AA-AB41165 BDC-U Bluetooth 5.3 Receiver 
- [AA-AB41165](https://store.sure-electronics.com/product/815)
- QCC5171
- ~40 EUR
- Receiver, Analog RCA, coaxial, optical out.

<img src="./images/AA-AB41165.png" height=200>


### Host MCU UART GATT Command Support Comparison

For DIY builders wanting an external host microcontroller (like an ESP32-S3 or STM32) to read and write GATT commands (such as VCS Volume, VOCS Offsets, BASS Scan commands, and device metadata), the choice of module firmware is critical:

| Module Family | Base SoC | Physical UART Pins? | MCU AT Command GATT Control? | Documented AT Spec? | Recommended for Host MCU GATT Control? |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Feasycom FSC-BT1058 / FSC-BT1057** | QCC5181 / QCC5171 | Yes (`TXD`/`RXD`) | **YES (Full AT Command Stack)** | **Yes (Public PDF Datasheet)** | **BEST CHOICE** (Native MCU UART AT Stack) |
| **Feasycom FSC-BT1038A / FSC-BT1038B** | QCC3083 / QCC3084 | Yes (`TXD`/`RXD`) | **YES (Full AT Command Stack)** | **Yes (Public PDF Datasheet)** | **EXCELLENT** (Compact Mid-Tier AT Stack) |
| **Sky Jiarun SJR-BTM581 / SJR-BTM384** | QCC5181 / QCC3084 | Yes (Castellated) | Limited (Pre-flashed standalone firmware) | Partial | Needs custom firmware or seller AT flash |
| **Generic AliExpress Decoder Boards** | QCC5181 / QCC3095 | Yes (Headers) | Standalone Only | No | Avoid for MCU GATT control (Fixed firmware) |
| **WONDOM BEB1 / BEA1 Series** | QCC5171 / QCC5181 | Yes (Header) | Standalone Only | No | Optimized for standalone DAC output |

#### Why Feasycom Modules Stand Out for Host MCU Integration:
1. **Unencrypted AT Firmware:** Feasycom writes custom module-level firmware exposing rich AT commands over UART (115200 to 921600 baud).
2. **Native GATT Commands over UART:**
   - `AT+GATT...`: Read/Write GATT characteristics on remote slaves or local GATT servers.
   - `AT+LEAUDIO=...`: Directly control LE Audio roles (Broadcaster vs. Receiver/Sink), BIG/BIS stream parameters, and BASS scan execution.
   - `AT+VOL...` / `AT+VOCS...`: Execute VCS master volume and VOCS gain offset commands over UART.
3. **No Qualcomm NDA Required:** Unlike raw Qualcomm SoCs requiring Qualcomm's ADK (Audio Development Kit) under strict commercial NDA, Feasycom modules allow complete MCU control over simple ASCII/Hex AT serial strings.

---

## 5. Hardware Integration & Microcontroller (ESP32-S3) Interfacing

Connecting a Qualcomm Auracast module to a host microcontroller (such as the **ESP32-S3**) provides full digital control, custom EQ, network management, and external DAC routing.

### Hardware Connection Topology

```
+-------------------------+             +--------------------------+
|  Qualcomm Module        |             |  ESP32-S3 Microcontroller|
|  (e.g., QCC5181 /       |             |  (Host Controller & DSP) |
|   BTM581)               |             |                          |
|                         |             |                          |
|  TXD (UART)  -----------+-----------> | RX Pin (UART Control)    |
|  RXD (UART) <-----------+-----------  | TX Pin (UART Control)    |
|                         |             |                          |
|  I2S_BCLK --------------+-----------> | GPIO (I2S Bit Clock)     |
|  I2S_LRCK --------------+-----------> | GPIO (I2S Word Select)   |
|  I2S_DOUT --------------+-----------> | GPIO (I2S Data In)       |
|  I2S_MCLK (Optional) ---+-----------> | GPIO (I2S Master Clock)  |
+-------------------------+             +--------------------------+
                                                     |
                                                     v
                                        +--------------------------+
                                        | External I2S DAC         |
                                        | (PCM5102A / ES9023)      |
                                        +--------------------------+
```

### Crucial Firmware & Hardware Integration Tips

1. **I²S Clock Configuration (Master vs. Slave Mode):**
   - By default, most pre-flashed Qualcomm modules operate as **I²S Master** (generating BCLK and LRCK).
   - Configure the receiving device (ESP32-S3 or external DAC) as **I²S Slave**.
2. **Master Clock (MCLK):**
   - Certain high-performance DACs (e.g., ESS Sabre ES9023/ES9038) require a Master Clock (MCLK), typically 12.288 MHz or 24.576 MHz. Ensure your module firmware exposes MCLK (supported on QCC5181 and QCC3095).
3. **Firmware Encryption & Vendor AT Commands:**
   - Low-cost pre-flashed modules on AliExpress carry seller-specific encrypted firmware.
   - For custom MCU control (switching Auracast channels, adjusting volume via UART), choose modules with documented AT command sets (such as **Feasycom FSC-BT1058**).

---

## 6. External Links & Authoritative References

- [Bluetooth SIG Auracast Overview & Technical Resource Center](https://www.bluetooth.com/auracast/)
- [Bluetooth SIG LE Audio Core Specification (ISOC / BIS / BIG)](https://www.bluetooth.com/specifications/le-audio/)
- [Fraunhofer IIS LC3 & LC3plus Codec Documentation](https://www.iis.fraunhofer.de/en/ff/amm/communication/lc3.html)
- [ETSI TS 103 634 LC3plus High-Resolution Specification](https://www.etsi.org/deliver/etsi_ts/103600_103699/103634/01.04.01_60/ts_103634v010401p.pdf)
- [Qualcomm Snapdragon Sound & QCC5181 Product Page](https://www.qualcomm.com/products/application/audio/qcc5100-series/qcc5181)
- [Qualcomm QCC3084 Mid-Tier Audio SoC](https://www.qualcomm.com/products/application/audio/qcc3000-series/qcc3084)
- [Feasycom Bluetooth LE Audio & Auracast Modules](https://www.feasycom.com/)
- [Search QCC5181 I2S Modules on AliExpress](https://www.aliexpress.com/w/wholesale-QCC5181-I2S-module.html)
- [Search QCC3084 I2S Modules on AliExpress](https://www.aliexpress.com/w/wholesale-QCC3084-I2S-module.html)
- [What is the QCC3091 Chip?](https://besttechradar.com/what-is-the-qcc3091-chip/)
- [QCC3072 VS QCC5171](https://www.feasycom.com/qcc3072-vs-qcc5171-bluetooth-module/)



