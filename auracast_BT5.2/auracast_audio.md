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
- **Broadcast Isochronous Streams (BIS):** The logical transport mechanism used by the broadaster to transmit one or more audio channels (e.g., Left Channel, Right Channel, or mono mix) unidirectionally without individual receiver handshakes or acknowledgments.
- **Broadcast Isochronous Group (BIG):** A collection of one or more synchronized Broadcast Isochronous Streams (BIS). For instance, a stereo broadcaster places the Left BIS and Right BIS inside a single BIG so receivers can reconstruct synchronous stereo sound.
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

<img src="./images/codec_table.png" width=400>

---

## 3. Qualcomm Auracast SoC & Chipset Matrix

Qualcomm's **QCC51xx** (Premium) and **QCC30xx** (Mid-Tier) Bluetooth System-on-Chips dominate high-performance DIY and commercial audio implementations.

### Detailed Qualcomm Chip Matrix

| Chip Model | Tier | BT Version | LE Audio / Auracast | DSP Architecture | aptX Lossless Cap | Hardware Digital Interfaces | Target Application |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **QCC5181** | Premium | 5.4 (Dual-Mode) | **Yes** (BIS/BIG) | Dual 240 MHz Kalimba | 24-bit / 96 kHz | I²S (Master/Slave), TDM, SPDIF, USB | High-End Speakers, Audiophile Receivers |
| **QCC5171** | Premium | 5.3 (Dual-Mode) | **Yes** (BIS/BIG) | Dual 240 MHz Kalimba | 24-bit / 96 kHz | I²S, TDM, SPDIF, USB | Premium Headsets & Receiver Boards |
| **QCC3095** | Next-Gen Mid | 5.4 | **Yes** (BIS/BIG) | Single 240 MHz (Upgraded) | 24-bit / 48 kHz | I²S, SPDIF, USB | High-Quality Receiver Modules & DACs |
| **QCC3091** | Next-Gen Mid | 5.4 | **Yes** (BIS/BIG) | Single 240 MHz Kalimba | 24-bit / 48 kHz | I²S, SPDIF | TWS Earbuds & Receiver Boards |
| **QCC3086** | Mid Broadcaster | 5.4 | **Yes** (BIS Broadcaster) | Single 240 MHz Kalimba | 16-bit / 44.1 kHz | I²S, USB Audio | USB-C Transmitters & Broadcast Hubs |
| **QCC3084** | Mid-Tier | 5.4 | **Yes** (BIS Transceiver)| Single 240 MHz Kalimba | 16-bit / 44.1 kHz | I²S, PCM, SPDIF | Auracast Dongles, Mid-Tier Receivers |
| **QCC3081** | Mid-Tier | 5.4 | **Yes** (BIS Receiver) | Single 240 MHz Kalimba | 16-bit / 44.1 kHz | I²S, Analog | Earbuds, Compact Audio Receivers |
| **QCC3071 / 3072**| Early Mid | 5.3 | **Yes** (BIS Transceiver)| Single 120 MHz Kalimba | 16-bit / 44.1 kHz | I²S, PCM | Budget LE Audio Transceivers |
| **QCC5125** | Legacy Premium| 5.1 | **NO** (Classic Only) | Dual 120 MHz Kalimba | Not Supported | I²S, SPDIF | **AVOID** for Auracast (Classic Only) |
| **QCC3034 / 3031** | Legacy Mid | 5.0 / 5.1 | **NO** (Proprietary Broadcast Only)| Single 120 MHz Kalimba | Not Supported | I²S, Analog, SPDIF | **AVOID** for Auracast (Proprietary BT Broadcast) |
| **QCC3021** | Legacy Entry | 5.0 | **NO** (Classic Only) | Single 120 MHz Kalimba | Not Supported | I²S, Analog | **AVOID** for Auracast (Classic Only) |

### Qualcomm Chip Family Breakdown

#### Premium Tier (QCC5181 / QCC5171)
- **QCC5181:** The gold standard for DIY active speakers and broadcast transmitters. Features dual 240 MHz Kalimba DSPs, dedicated hardware cryptographic engine, native Bluetooth 5.4 LE Audio, and direct **I²S / TDM / S/PDIF** routing. Supports up to 24-bit/96kHz audio processing and Snapdragon Sound.
- **QCC5171:** Previous generation premium SoC. Supports full LE Audio/Auracast and high-resolution codecs. Commonly found on ready-made decoder breakout boards.

#### Mid-Tier Broadcasters & Transceivers (QCC3086 / QCC3084 / QCC3095)
- **QCC3086:** Specifically configured by Qualcomm as a dedicated **Broadcast Hub Transmitter**. Powers USB-C Auracast transmitter dongles.
- **QCC3084:** Transceiver SoC capable of acting as either an Auracast Broadcaster or Receiver. Highly popular on AliExpress castellated DIY modules (e.g., BTM384).
- **QCC3095:** Bridges mid-tier and premium tiers. Offers an upgraded 240 MHz Kalimba DSP with lower DAC noise floor, supporting up to 24-bit/48kHz audio.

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

#### 0.1: QCC5181/QCC3095 Bluetooth Digital Interface Module
 - [QCC5181/QCC3095 Bluetooth Digital Interface Module](https://www.aliexpress.com/item/1005009728699981.html)
 - [ABKQ-QCC5181/QCC3095 Bluetooth Digital Interface](https://www.aliexpress.com/item/1005012526768486.html)
 - ~21 EUR (QCC3095)
 - ~35 EUR (QCC5181)
 - I2S output through 2.54 mm pin headers
 
 <img src="./images/QCC5181_QCC3095_module.avif" height=200>


#### 0.2 "Fever-grade" JCZY-QHD384 (Qualcomm QCC3084)
- [JCZY-QHD384](https://www.aliexpress.com/item/1005097903844607.html)
- [QCC3084 PCM5102 Lossless Decoder](https://www.aliexpress.com/item/1005009959523131.html)
- On-board DAC.
- Analog in, analog out. No digital output!?
- ~50 EUR

<img src="./images/JCZY-QHD384.png" height=200>

#### 0.3: QCC3084 + PCM5102A decode board
- AVOID the QCC5124/ QCC5125 variants (not BT5.2/Auracast)
- [QCC3084 + PCM5102A decode board](https://www.aliexpress.com/item/1005012178945789.html)
- [QCC3084 Bluetooth 5.1 +PCM5102A DAC Decode I2S USB Sound Card](https://www.aliexpress.com/item/1005008744634591.html)
- ~20 EUR

<img src="./images/QCC3084_PCM5102A_card1.avif" height=200> 
<img src="./images/QCC3084_PCM5102A_card2.avif" height=200>

#### 0.4: Nvarcher QCC5181 Bluetooth 5.4 LDAC Module
- [Nvarcher QCC5181 Bluetooth 5.4 LDAC Module](https://www.aliexpress.com/item/1005012764663059.html)
- ~40 EUR
- BT-antenna
- I2S output

<img src="./images/Nvarcher_QCC5181.png" height=200>

### 0.5: QCC3084 Bluetooth 5.4 Receiver USB Card
- [QCC3084 Bluetooth 5.4 Receiver USB Card](https://www.aliexpress.com/item/1005008496015699.html)
- I2S output
- ~28 EUR

<img src="./images/QCC3084_receiver1.avif" height=200>  
<img src="./images/QCC3084_receiver2.avif" height=200>

#### 1. SJR-BTM581 (Qualcomm QCC5181)
- **Form Factor:** Castellated 20-pin SMT module or mounted on DIP breakout board.
- **Digital Audio Interfaces:** Exposed I²S (Master/Slave mode), S/PDIF digital output, USB Audio input.
- **Features:** Bluetooth 5.4, LE Audio / Auracast BIS receiver & transmitter, aptX Lossless, dual 240 MHz Kalimba DSP.
- **Sourcing:** Available on **AliExpress** (search: `QCC5181 I2S module` or `BTM581 Bluetooth board`).
  - ~25 EUR

<img src="./images/SJR-BTM581.avif" height="200">


#### 2.1 SJR-BTM384 / Feasycom FSC-BT1038B (Qualcomm QCC3084)

- **Form Factor:** Compact castellated surface-mount module / DIP adapter.
- **Digital Audio Interfaces:** Hardware I²S (BCLK, LRCK, DATA, MCLK), PCM, S/PDIF.
- **Features:** Bluetooth 5.4, LE Audio / Auracast support, low power consumption. Excellent choice for compact multi-room receiver nodes.
- **Sourcing:** Available on **AliExpress** and **Feasycom Store** (search: `QCC3084 I2S module` or `FSC-BT1038B`).
  - ~10 EUR

<img src="./images/SJR-BTM384.avif" height="200">



#### 3. Feasycom FSC-BT1058 & FSC-BT1057 (QCC5181 & QCC5171)
- **Form Factor:** Industrial-grade castellated Bluetooth module.
- **Digital Audio Interfaces:** I²S output, I²S input, PCM, USB.
- **Features:** Full Auracast broadcast & receiver stack, transparent AT command control via UART, custom antenna options (IPEX connector or PCB antenna).
- **Sourcing:** Direct from **Feasycom** or via **AliExpress** (search: `Feasycom FSC-BT1058` / `FSC-BT1057`).
  - ~13 EUR

<img src="./images/FSC-BT1058.webp" height="200">

#### 4. WONDOM / Sure Electronics BEB Series (QCC5171 / QCC5181 Receiver Boards)
- [WONDOM AA-AB41163](https://www.audiophonics.fr/en/bluetooth-modules-wireless-reception/wondom-aa-ab41163-beb1-p-19277.html)
- [Qcc5171 ldac lossless wireless audio receiver-beb1](https://www.aliexpress.com/item/1005012261465683.html)
- **Form Factor:** Fully assembled PCB with 3.3V LDO, USB-C power, 3.5mm AUX, and exposed pin headers for I²S/SPDIF.
- **Digital Audio Interfaces:** 5-pin I²S Header (GND, 3.3V, MCLK, BCLK, LRCK, DATA).
- **Sourcing:** Available on **Amazon**, **eBay**, and **WONDOM store** (search: `WONDOM QCC5171` or `BEB Bluetooth Audio Board`).
  - ~39 EUR

<img src="./images/wondom-aa-ab41163-beb1.jpg" height="200">

#### 5. Commercial USB-C Auracast Broadcaster Dongles (QCC3086 / QCC3084)
- **Form Factor:** Plug-and-play USB dongle with audio transmitter firmware.
- **Functionality:** Acts as the Auracast Broadcaster (hub). Plugs into PC, smartphone, or TV to stream LC3 audio over Auracast.
- **Sourcing:** Available on **Amazon** and **AliExpress** (search: `Auracast USB Transmitter` or `QCC3086 Dongle`).

<img src="./images/BT53_dongle.avif" height=200>

#### 6. Sure / WONDOM AA-AB41159 BEA1 Bluetooth 5.3 Receiver
- [AA-AB41159](https://store.sure-electronics.com/product/796)
- QCC5171
- ~30 EUR
- Receiver, Analog RCA, coaxial, optical out.

<img src="./images/AA-AB41159.jpg" height=200>


#### 7. Sure / WONDOM AA-AB41165 BDC-U Bluetooth 5.3 Receiver 
- [AA-AB41165](https://store.sure-electronics.com/product/815)
- QCC5171
- ~40 EUR
- Receiver, Analog RCA, coaxial, optical out.

<img src="./images/AA-AB41165.png" height=200>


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



