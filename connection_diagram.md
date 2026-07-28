# forestChirp Node Connection Diagram & Assembly Guide

This document provides a comprehensive connection diagram and pin-mapping guide for assembling a single **forestChirp** audio node.

---

## 1. System Overview & Stacked Connection

The core of each node is the **Seeed Studio XIAO ESP32-S3** plugged directly into the **Wio-SX1262 LoRa expansion board** via the Board-to-Board (B2B) connector on the underside of the XIAO.
*   **LoRa Control Lines (NSS, DIO1, NRST, BUSY)** and the **SPI Bus (SCK, MISO, MOSI)** are pre-wired through this underside B2B connector. No manual wiring is required for the radio module itself.
*   The **left and right pin headers** on the top side of the XIAO remain completely open and accessible for plugging in female Dupont wires.

> [!NOTE]
> **Pin Header Physical vs. Electrical Compatibility:**
> *   **Physical Compatibility:** The pin headers on the Wio-SX1262 LoRa board are physically identical in layout, pitch (2.54mm), and spacing to the standard pin headers on the XIAO ESP32-S3 module, conforming to the Seeed Studio XIAO 14-pin footprint (7 pins per side).
> *   **Electrical/Signal Compatibility:** 
>     *   *In our B2B stacked configuration:* The LoRa control lines and SPI bus are routed entirely through the underside 30-pin Board-to-Board (B2B) connector. This keeps the XIAO ESP32-S3's side pin headers electrically free and open for external wiring.
>     *   *In a through-hole stacked configuration (non-B2B version):* The LoRa module uses standard pin headers to route SPI and control lines, occupying pins D0 (DIO1), D1 (BUSY), D2 (RST), D3 (NSS), D4 (RF_SW), D8 (SCK), D9 (MISO), and D10 (MOSI). In that setup, those pins are electrically shared and cannot be used for external peripherals.

### 🚀 Decoupled Pin Design
By using Dupont wires directly to the XIAO headers, we have optimized the pin assignments to keep the SPI bus fully reserved for LoRa:
*   **LoRa SPI Pins (D8, D9, D10):** These pins are fully reserved for the SX1262 LoRa SPI interface. They are pre-wired through the underside B2B connector and require no external connections.
*   **I2S DAC Bus:** Routed to **D5 (BCLK)**, **D3 (LRCK)**, and **D4 (DIN)**. This avoids any overlap with the LoRa SPI bus and frees the UART programming pins (D6/D7).

---

## 2. Pin Mapping Table

| Pin / Pad | ESP32-S3 GPIO | Pin Type | Function / Role | Signal Level / Status | Connected to Module / Pin |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **D0** | GPIO 1 | Edge Pin | SD CS | Digital Output (active-LOW) | Connected to Micro-SD Card CS pin. Reclaimed from Potentiometer 1. |
| **D1** | GPIO 2 | Edge Pin | Potentiometer 2 | Analog input | Connected to Potentiometer 2 wiper (volume control). |
| **D2** | GPIO 3 | Edge Pin + B2B | Amp Mute / Vsense | Dual-Function: Digital Output (Mute) & Analog Input (Vsense) | Connects to TPA311x **MUTE/SD** via 1k Ohm series resistor. |
| **D3** | GPIO 4 | Edge Pin | I2S LRCK | AC clock (I2S Word Select) | PCM5102A DAC **LCK** (I2S Word Select). Moved off D7 to avoid UART RX conflict. |
| **D4** | GPIO 5 | Edge Pin | I2S DIN | High-frequency AC data stream (I2S Data) | PCM5102A DAC **DIN** (I2S Data). Moved off D6 to avoid UART TX conflict. |
| **D5** | GPIO 6 | Edge Pin | I2S BCK | High-frequency AC clock (I2S Bit Clock) | PCM5102A DAC **BCK** (I2S Clock). |
| **D6** | GPIO 43 | Edge Pin | External LED | Digital Output (active-HIGH) | Connected to the status LED built into the external push button. |
| **D7** | GPIO 44 | Edge Pin | External Button | Digital Input (active-LOW) | Connected to the external push button (active-LOW, uses internal pull-up). |
| **D8** | GPIO 7 | Edge Pin + B2B | LoRa & SD SPI SCK | Shared SPI Clock (SCK). Idle LOW from ESP. | Pre-wired to SX1262 **SCK** and connected to SD Card **SCK**. |
| **D9** | GPIO 8 | Edge Pin + B2B | LoRa & SD SPI MISO | Shared SPI Master In Slave Out (MISO). | Pre-wired to SX1262 **MISO** and connected to SD Card **MISO**. *Must float/tri-state when SD CS is HIGH.* |
| **D10** | GPIO 9 | Edge Pin + B2B | LoRa & SD SPI MOSI | Shared SPI Master Out Slave In (MOSI). Idle LOW from ESP. | Pre-wired to SX1262 **MOSI** and connected to SD Card **MOSI**. |
| **MTCK** | GPIO 39 | B2B + Underside JTAG Pad | LoRa DIO1 | Active-HIGH (interrupt trigger) | Pre-wired internally via B2B to SX1262 **DIO1** (Packet interrupt / Sleep Wakeup). |
| **MTDO** | GPIO 40 | B2B + Underside JTAG Pad | LoRa BUSY | Active-HIGH (modem busy status) | Pre-wired internally via B2B to SX1262 **BUSY** (Modem status indicator). |
| **MTDI** | GPIO 41 | B2B + Underside JTAG Pad | LoRa NSS | Active-LOW select, pulled HIGH when inactive | Pre-wired internally via B2B to SX1262 **NSS** (SPI Chip Select). |
| **MTMS** | GPIO 42 | B2B + Underside JTAG Pad | LoRa RST | Active-LOW reset | Pre-wired internally via B2B to SX1262 **RST** (Active-low hardware reset). |
| **3V3** | — | Edge Pin | 3.3V Power Output | Steady 3.3V DC output | Regulated 3.3V output from onboard buck converter. |
| **GND** | — | Edge Pin | System Ground | 0V Reference ground | Common Ground Rail (Buck Vout-, DAC GND, Amp GND). |
| **5V** | — | Edge Pin | 5V Power Output/Input | Steady 5.0V DC input/output | Input from external 5 V buck converter **Vout+** & DAC **VCC**. |
| — | GPIO 0 | Onboard (XIAO module) | BOOT Button | Active-LOW, weak internal pull-up | Onboard active-LOW BOOT button. Held LOW to enter serial bootloader mode during reset. |
| — | — | Onboard (XIAO module) | RESET Button | Active-LOW, hardware pull-up | Hardware reset pin. Restarts the ESP32-S3 when pulled LOW. |
| **GPIO 21** | GPIO 21 | Onboard (XIAO / Wio) | User LED / User Button | Active-LOW, hardware/internal pull-up | Shared: Onboard yellow/orange User LED (active-LOW) on the XIAO module, and pre-wired to Wio-SX1262 User Button (active-LOW). |
| **GPIO 48** | GPIO 48 | Onboard (Wio Shield) | Status LED | Active-HIGH, weak internal pull-down | Onboard Wio-SX1262 green LED (active-HIGH) for visual alerts / status checks. |
| — | — | Onboard (XIAO module) | Battery Charge LED | Active-LOW (active during charging) | Hard-wired charge status LED. On when USB power is charging a battery connected to the bottom XIAO pads. |
| **BAT+** | — | XIAO underside SMD Pad | Battery Positive Input | Analog battery voltage range (3.0V - 4.2V) | Not used. |
| **BAT-** | — | XIAO underside SMD Pad | Battery Negative / GND | 0V Reference ground | Not used. |
| **USB D+** | GPIO 20 | XIAO underside SMD Pad | USB Data Positive | High-speed differential AC data line | Native USB D+ data line. Can be configured as ADC. |
| **USB D-** | GPIO 19 | XIAO underside SMD Pad | USB Data Negative | High-speed differential AC data line | Native USB D- data line. Can be configured as ADC. |

---

## 3. Power Distribution Wiring

The system runs on a **3S 18650 Li-ion battery pack (11.1V - 12.6V)**, which directly powers the high-voltage audio amplifier. A DC-DC buck converter steps this down to a stable 5.0V to power the microcontroller and the DAC.

```
                  +-----------------------------------+
                  |   3S 18650 Battery (11.1V-12.6V)   |
                  +-------+-------------------+-------+
                          |                   |
                     (BAT+ / 12V)        (BAT- / GND)
                          |                   |
       +------------------+                   +------------------+
       |                                                         |
       v                                                         v
  +----+----+   (12V Vin)                                   +----+----+   (Power Ground)
  | TPA311x | <-------------------------------------------> | TPA311x |
  | Amp VCC |                                               | Amp GND |
  +---------+                                               +---------+
       |                                                         |
       v                                                         v
  +----+----+   (12V Vin)                                   +----+----+   (Power Ground)
  | DC-DC   | <-------------------------------------------> | DC-DC   |
  | Buck IN+|                                               | Buck IN-|
  +----+----+
       |                                                         |
  (5.0V Vout+)                                              (5.0V Vout-)
       |                                                         |
       +----------+-----------------------+                      +----------+--------------------+
       |          |                                              |          |
       v          v                                              v          v
  +----+----+ +---+----+                                    +----+----+ +---+----+
  | XIAO 5V | | DAC    |                                    | XIAO    | | DAC    |
  |   Pin   | | VCC    |                                    |   GND   | | GND    |
  +---------+ +--------+                                    +---------+ +--------+
```

---

## 4. Module-by-Module Connection Details

### A. PCM5102A I2S DAC Module
The PCM5102A converts the digital audio stream to analog. Because I2S has been relocated to unshared pins, you can connect directly to D3, D4, and D5.

*   **VCC** -> **5V** (from Buck Converter Vout+)
*   **GND** -> **GND** (System Ground)
*   **BCK** -> **D5** of XIAO
*   **LCK** -> **D3** of XIAO
*   **DIN** -> **D4** of XIAO
*   **SCK** -> **GND** (Analog System Clock: **Must be connected to GND** to trigger the internal PLL for generating SCK from BCK. If left floating, the DAC will not output audio!)

> [!IMPORTANT]
> **Solder Jumpers on the back of the PCM5102A board:**
> Common purple breakout boards (GY-PCM5102) have four solder jumpers on the back marked 1,2,3,4. Ensure they are configured as follows (typically by bridging the pads to the ground side, marked 'L' or GND):
> 1.  **FLT** (Filter Select): **GND** (Normal latency / low group delay)
> 2.  **DEMP** (De-emphasis Control): **GND** (De-emphasis off)
> 3.  **XSMT** (Soft Mute): **VCC** or **3.3V** (Pull high to unmute. **Do NOT leave this floating or connected to GND**, otherwise the output will be muted!)
> 4.  **FMT** (Format Select): **GND** (I2S format)

*   **L-OUT** / **R-OUT** -> Connect **L-OUT** (or **R-OUT**) to the Amplifier's `IN+` pin.
*   **AGND** -> Connect to the Amplifier's `IN-` pin (analog ground reference).

### B. TPA3118 Mono Amplifier Module
This module amplifies the mono analog signal to drive the Visaton speaker.

> [!IMPORTANT]
> **Power Supply Constraint:** The TPA311x amplifier requires a **minimum supply of 8.0V** to function. It will remain completely silent if powered by a 5V source or directly from the ESP32's USB power. Tie VCC directly to the battery rail (11.1V - 12.6V).

*   **VCC / PVCC** -> **+12V** (direct from battery, minimum 8.0V required)
*   **GND** -> **GND** (Power Ground)
*   **IN+** -> **L-OUT** (from DAC)
*   **IN-** -> **AGND** (from DAC)
*   **MUTE / SD / EN** -> Connect to **D2** of XIAO via a **1 kOhm series resistor**.
    *   *Note: Pin D2 (GPIO 3) acts as a dual-function line. When the ESP32 is asleep or idle, it drives D2 LOW to mute the amplifier. During audio playback, it sets D2 to high-impedance INPUT mode, allowing the TPA board's internal 100k pull-up (combined with an external 22k pull-down) to pull the SD pin to ~2.16V (unmuting it) and reads the scaled analog voltage to measure battery levels. Since it is now on a dedicated GPIO, SPI MISO traffic on D9 will not interfere with the amplifier.*
*   **OUT+** / **OUT-** -> Connect directly to the **Visaton FR 8 WP Speaker** terminals.

### C. Potentiometers (Optional Parameters Control)
> [!NOTE]
> **Potentiometer 1 (Frequency control on D0) has been disabled** in the default firmware configuration to reclaim GPIO 1 (`D0`) for the Micro-SD card's Chip Select (`CS`) line. Only Potentiometer 2 (Volume control on D1) is currently active.

*   **Potentiometer 2 (Volume)**:
    *   **VCC** -> Connect to the **3V3** header pin of the XIAO.
    *   **GND** -> Connect to the **GND** header pin of the XIAO.
    *   **Wiper** -> Connect to **D1** of the XIAO.

### D. External Push Button & Built-in Status LED
An external push button with a built-in status LED is connected to control the system and display activity:
*   **External Button**:
    *   **Terminal 1** -> Connect to **D7** of the XIAO.
    *   **Terminal 2** -> Connect to **GND** of the XIAO.
    *   *Note: Active-LOW configuration. In software, the internal pull-up resistor is enabled on D7, so no external resistor is required.*
*   **Built-in Status LED**:
    *   **Anode (+)** -> Connect to **D6** of the XIAO via a **330 Ohm series resistor**.
    *   **Cathode (-)** -> Connect to **GND** of the XIAO.
    *   *Note: Active-HIGH configuration. When D6 is driven HIGH, the LED turns on. Because D6 is the UART TX pin, this LED will also flicker during bootloader upload or serial communication, acting as a TX activity indicator.*

### E. SX1262 LoRa Module (Wio Shield)
The Semtech SX1262 transceiver resides on the Wio expansion shield. The connections are pre-wired through the underside Board-to-Board (B2B) connector of the stacked XIAO module, freeing the side headers.
| Signal Type | Pin Name | XIAO Pin (GPIO) | Direction / Description |
| :--- | :--- | :--- | :--- |
| **SPI Bus** | **SCK** | D8 (GPIO 7) | **Output (Master):** SPI Clock, driven actively by the ESP32 up to 16 MHz. |
| **SPI Bus** | **MISO** | D9 (GPIO 8) | **Input (Master):** SPI Master In Slave Out. Dedicated line (no longer shared with amplifier mute). Tri-stated by SX1262 when NSS is HIGH. |
| **SPI Bus** | **MOSI** | D10 (GPIO 9) | **Output (Master):** SPI Master Out Slave In, driven actively by the ESP32. |
| **Control** | **NSS** | — (GPIO 41) | **Output:** Active-LOW SPI Chip Select, driven by the ESP32-S3 via bottom JTAG pad to select the SX1262. |
| **Control** | **RST** | — (GPIO 42) | **Output:** Active-LOW hardware Reset, driven by the ESP32-S3 via bottom JTAG pad. |
| **Control** | **BUSY** | — (GPIO 40) | **Input:** Busy indicator from the SX1262, received by the ESP32-S3 via bottom JTAG pad. |
| **Control** | **DIO1** | — (GPIO 39) | **Input:** Multi-purpose interrupt, received by the ESP32-S3 via bottom JTAG pad. Triggers wake-up from light sleep. |
| **RF Switch** | **RF_SW** | — (GPIO 38) | **Output:** Enables VDD for the PE4259 RF switch when HIGH. Handled internally or disabled. |
| **RF Switch** | **DIO2** | Pre-wired (Internal) | Configured via firmware (`setDio2AsRfSwitch(true)`) to dynamically toggle between RX and TX modes. |

### F. Micro-SD Card Reader Module (SPI)
To expand storage for high-quality audio libraries, connect a **3.3 V-only** Micro-SD card slot breakout module (without active 5V level-shifter buffer ICs) to the shared SPI bus:
*   **CS (Chip Select)** -> Connect to **D0** (GPIO 1) of the XIAO.
*   **SCK (SPI Clock)** -> Connect to **D8** (GPIO 7) of the XIAO.
*   **MISO (Data Out)** -> Connect to **D9** (GPIO 8) of the XIAO.
*   **MOSI (Data In)** -> Connect to **D10** (GPIO 9) of the XIAO.
*   **VCC** -> Connect to the **3V3** header pin of the XIAO (requires 3.3V power).
*   **GND** -> Connect to the **GND** header pin of the XIAO.

> [!WARNING]
> **Level Shifter MISO Bus Collisions:**
> Do not use common 5V level-shifted SD card breakouts (which have a level shifter IC like the `74LVC125A` with the MISO `OE` pin hardwired to GND). These buffers actively drive the MISO pin even when the SD card CS is HIGH, which blocks all SPI communication for the LoRa module. 
> *Use a direct, passive 3.3V breakout connector.*

---

## 5. Wiring Diagram (Mermaid Visualization)

```mermaid
graph TD
    %% Styling
    classDef power fill:#fadbd8,stroke:#cd6155,stroke-width:2px;
    classDef signal fill:#ebf5fb,stroke:#2980b9,stroke-width:2px;
    classDef audio fill:#e8f8f5,stroke:#117a65,stroke-width:2px;
    classDef module fill:#fcf3cf,stroke:#b7950b,stroke-width:2px;

    %% Modules
    subgraph Pwr [Power Source & Regulation]
        Batt[3S Battery Pack<br>11.1V - 12.6V]:::power
        Buck[DC-DC Buck Converter<br>12V to 5.0V]:::power
    end

    subgraph MCU [Control Center]
        XIAO[XIAO ESP32-S3<br>Stacked on Wio-SX1262]:::module
    end

    subgraph Aud [Audio Output Pipeline]
        DAC[PCM5102A I2S DAC]:::module
        Amp[TPA311x Amp]:::module
        Spk((Visaton Speaker)):::audio
    end

    %% Wiring Connections
    Batt -- "12V (BAT+)" --> Amp
    Batt -- "12V (BAT+)" --> Buck
    
    Buck -- "5V Vout+" --> XIAO
    Buck -- "5V Vout+" --> DAC
    
    subgraph Mon [Telemetry Divider]
        R_ext[Resistor R_ext<br>22k Ohm]:::power
        R_iso[Resistor R_iso<br>1k Ohm]:::power
    end

    %% Audio Pins
    XIAO -- "D5 (GPIO 6) - BCLK" --> DAC
    XIAO -- "D3 (GPIO 4) - LRCK" --> DAC
    XIAO -- "D4 (GPIO 5) - DIN" --> DAC
    
    %% Dedicated Mute / Vsense Line
    XIAO -- "D2 (GPIO 3) - SD/Vsense" --> R_iso
    R_iso --- Amp_Mute[Amp MUTE/SD pin]
    Amp_Mute --- R_ext
    R_ext --- GND[System GND]
    
    %% Audio signals
    DAC -- "L-OUT" --> Amp
    DAC -- "AGND" --> Amp
    Amp -- "OUT+ / OUT-" --> Spk
    
    %% Common GNDs
    Batt -.-> GND
    Buck -.-> GND
    XIAO -.-> GND
    DAC -.-> GND
    Amp -.-> GND
    
    class Batt,Buck power;
    class XIAO,DAC,Amp module;
    class Spk audio;
```

---

## 6. Audio Distortion Debugging Status

During the calibration and testing phases, a persistent, volume-correlated audio distortion was observed across all DSP modes (including pure integer-only downscaling). 

### Diagnostics Executed
1. **DAC Hardware Swapping:** The DAC module was swapped for an identical unit; the distortion remained identical.
2. **Amplifier Bypass:** Head-to-head testing using high-impedance headphones connected directly to the DAC's 3.5 mm output jack confirmed that the distortion is generated at or before the DAC output stage, completely ruling out the TPA3118 amplifier.
3. **I2S Pin Relocation:** Moved the I2S clocks away from the UART serial console pins (D6/D7) to D9/D10 to eliminate capacitive bus loading from the on-board serial bridge chip.
4. **Data Format Testing:** Tested swapping between standard I2S (Philips standard) and Left-Justified (MSB aligned) formats in software; the distortion signature and character remained identical.
5. **Software Versioning:** Downward platform locking to older, mature Espressif core platforms (Arduino Core 2.0.16) showed no difference in behavior.
6. **VNEG Sag Behavior:** Measured the VNEG negative charge pump rail on the DAC (Pin 5). It reads -3.3 V during silence, but sags to -2.2 V during playback (despite the analog output loading being >1M Ohm to GND). This indicates the internal charge pump is struggling under a high-frequency load, suggesting the digital signals may contain severe clock jitter or high-frequency digital noise.

---

## 7. Programming & Flashing Details (Hands-Free)

Because `I2S_DOUT` is routed to **D6** (GPIO 43) and `I2S_LRCK` is routed to **D7** (GPIO 44), these audio lines overlap with the ESP32-S3's default hardware programming UART TX/RX pins (`U0TXD`/`U0RXD`). 

During standard uploads, PlatformIO's `esptool.py` tries to load and run a **RAM Flasher Stub** that initializes the default UART pins for diagnostic logging. The electrical load from the connected PCM5102A DAC conflicts with this initialization, freezing the stub and causing `Unable to verify flash chip connection` or `No serial data received` errors. This previously forced manual BOOT + RESET button entry to upload code.

### The Solution
We bypass the RAM stub and write the flash directly using the ESP32-S3's native ROM bootloader commands. This is configured in `platformio.ini` by adding the `--no-stub` upload flag:

```ini
upload_speed = 460800
upload_flags = --no-stub
```

With this configuration:
*   Flashing is **100% automatic and hands-free**. You do not need to press the BOOT or RESET buttons on the board to upload.
*   The upload speed remains fast and stable at `460800` baud.

---

## 8. D2 Dual-Function Pin Control Strategy

To prevent hardware conflicts and digital noise coupling into the audio path, the ESP32-S3 coordinates the electrical state of **D2 (GPIO 3)** across three operational modes to handle both amplifier mute status and battery telemetry (Vsense) without conflicting with SPI MISO (D9):

| Mode / System State | D2 Pin Configuration | TPA311x Mute Status | Description / Notes |
| :--- | :--- | :--- | :--- |
| **A. Sleep / Idle / Boot** | `OUTPUT` driven `LOW` (0V) | Muted (0.11V on SD pin) | Low-power sleep or startup. Amplifier is silenced. |
| **B. Audio Playback** | `INPUT` (High-Impedance) | Unmuted (~2.16V on SD pin) | Playback active. TPA is unmuted via the 100k/22k divider. The ESP32's internal ADC1_CH2 reads the voltage on D2 to measure battery level. |
| **C. Audio Playback End** | `OUTPUT` driven `LOW` (0V) | Muted (0.11V on SD pin) | System transitions back to standby, silencing the speaker before sleep. |

### Software Transition Logic:
1. **No SPI wrappers:** Because the SPI MISO line (D9) is now dedicated, there is no need for SPI wrapping or pin-mode flipping during LoRa transactions.
2. **ADC wrapper:** Battery measurements are only executed during Audio Playback (`ampIsUnmuted == true`), ensuring the ADC does not sample the pin when held LOW.

---

## 9. PSRAM Runtime BIST (Built-In Self-Test) & Auto-Fallback

To handle manufacturing variations, physical failures (e.g., solder fatigue/fractures on the internal QFN bonding wires of the ESP32-S3R8 package), or potential RF noise coupling from the SX1262 LoRa module under maximum transmission load, the firmware implements a unified runtime memory verification strategy:

### Boot-Time BIST (Built-In Self-Test)
During system boot, the storage initialization block in `file_storage.cpp` executes a non-destructive BIST:
1. It initializes the PSRAM driver.
2. It allocates a small 4KB validation buffer directly in external SPIRAM (`MALLOC_CAP_SPIRAM`).
3. It performs a pattern verification sweep (alternating bit sequences `0x55`, `0xAA`, `0x00`, `0xFF`) to confirm raw signal integrity.

### Runtime Auto-Fallback Strategy
The self-test sets a global `psramOk` flag, allowing the firmware to automatically self-heal and adapt to the board's actual hardware state at runtime:
* **If BIST passes:** The system allocates its 6 MB audio file caching arena in PSRAM, and the I2S streaming buffers are instantiated in PSRAM to conserve internal memory.
* **If BIST fails (e.g., on Node A and Node C):** The system disables all PSRAM file caching APIs, logs a boot-time warning, and dynamically routes the streaming playback buffer into the internal static RAM (SRAM) at startup.

This self-detecting strategy allows all nodes (A, B, C, D, etc.) to run on the **exact same compiled firmware binary configuration** without custom manual config overrides.

