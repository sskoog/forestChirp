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
*   **I2S DAC Bus:** Routed to **D5 (BCLK)**, **D7 (LRCK)**, and **D6 (DIN)**. This avoids any overlap with the LoRa SPI bus.

---

## 2. Pin Mapping Table

| Pin / Pad | ESP32-S3 GPIO | Pin Type | Function / Role | Signal Level / Status | Connected to Module / Pin |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **D0** | GPIO 1 | Castellated Edge Pin | Free / Unused | High-impedance Input | Unused on B2B shield. Completely free for external user functions. |
| **D1** | GPIO 2 | Castellated Edge Pin | Free / Unused | High-impedance Input | Unused on B2B shield. Completely free for external user functions. |
| **D2** | GPIO 3 | Castellated Edge Pin | Free / Unused | High-impedance Input | Unused on B2B shield. Completely free for external user functions. |
| **D3** | GPIO 4 | Castellated Edge Pin | Free / Unused | High-impedance Input | Unused on B2B shield. Completely free for external user functions. |
| **D4** | GPIO 5 | Castellated Edge Pin | Free / Unused | High-impedance Input | Unused on B2B shield. Completely free for external user functions. |
| **D5** | GPIO 6 | Castellated Edge Pin | I2S BCK | High-frequency AC clock (I2S Bit Clock) | PCM5102A DAC **BCK** (I2S Clock). |
| **D6** | GPIO 43 | Castellated Edge Pin | I2S DIN | High-frequency AC data stream (I2S Data) | PCM5102A DAC **DIN** (I2S Data). |
| **D7** | GPIO 44 | Castellated Edge Pin | I2S LRCK | AC clock (I2S Word Select) | PCM5102A DAC **LCK** (I2S Word Select). |
| **D8** | GPIO 7 | Castellated Edge Pin | LoRa SPI SCK | High-frequency AC clock (SPI SCK). Idle LOW from ESP. | Pre-wired internally to SX1262 **SCK** (SPI Clock). |
| **D9** | GPIO 8 | Castellated Edge Pin | SPI MISO / Amp Mute | Double-Function: High-speed SPI MISO, and active-LOW Amp Mute (on standard nodes) | Shared line: Pre-wired internally to SX1262 **MISO** and externally wired to TPA311x **MUTE/SD** via 1k Ohm series resistor. Potentiometer sharing is disabled on Master (pure MISO). |
| **D10** | GPIO 9 | Castellated Edge Pin | LoRa SPI MOSI | High-frequency AC data (SPI MOSI). Idle LOW from ESP. | Pre-wired internally to SX1262 **MOSI** (SPI Master Out Slave In). |
| **—** | GPIO 39 | B2B Underside JTAG Pad | LoRa DIO1 | Active-HIGH (interrupt trigger) | Pre-wired internally via B2B to SX1262 **DIO1** (Packet interrupt / Sleep Wakeup). |
| **—** | GPIO 40 | B2B Underside JTAG Pad | LoRa BUSY | Active-HIGH (modem busy status) | Pre-wired internally via B2B to SX1262 **BUSY** (Modem status indicator). |
| **—** | GPIO 41 | B2B Underside JTAG Pad | LoRa NSS | Active-LOW select, pulled HIGH when inactive | Pre-wired internally via B2B to SX1262 **NSS** (SPI Chip Select). |
| **—** | GPIO 42 | B2B Underside JTAG Pad | LoRa RST | Active-LOW reset | Pre-wired internally via B2B to SX1262 **RST** (Active-low hardware reset). |
| **3V3** | — | Castellated Edge Pin | 3.3V Power Output | Steady 3.3V DC output | Regulated 3.3V output from onboard LDO. Unused. |
| **GND** | — | Castellated Edge Pin | System Ground | 0V Reference ground | Common Ground Rail (Buck Vout-, DAC GND, Amp GND). |
| **5V** | — | Castellated Edge Pin | 5V Power Output/Input | Steady 5.0V DC input/output | DC-DC Buck Converter **Vout+** & DAC **VCC**. |
| — | GPIO 0 | Onboard (XIAO module) | BOOT Button | Active-LOW, weak internal pull-up | Onboard active-LOW BOOT button. Held LOW to enter serial bootloader mode during reset. |
| — | — | Onboard (XIAO module) | RESET Button | Active-LOW, hardware pull-up | Hardware reset pin. Restarts the ESP32-S3 when pulled LOW. |
| **GPIO 21** | GPIO 21 | Onboard (XIAO / Wio) | User LED / User Button | Active-LOW, hardware/internal pull-up | Shared: Onboard yellow/orange User LED (active-LOW) on the XIAO module, and pre-wired to Wio-SX1262 User Button (active-LOW). |
| **GPIO 48** | GPIO 48 | Onboard (Wio Shield) | Status LED | Active-HIGH, weak internal pull-down | Onboard Wio-SX1262 green LED (active-HIGH) for visual alerts / status checks. |
| — | — | Onboard (XIAO module) | Battery Charge LED | Active-LOW (active during charging) | Hard-wired charge status LED. On when USB power is charging a battery connected to the bottom XIAO pads. |
| **BAT+** | — | XIAO underside SMD Pad | Battery Positive Input | Analog battery voltage range (3.0V - 4.2V) | Connects to the positive terminal of a 3.7V - 4.2V lithium-polymer battery. |
| **BAT-** | — | XIAO underside SMD Pad | Battery Negative / GND | 0V Reference ground | Connects to the negative terminal of the lithium battery (Ground). |
| **MTCK** | GPIO 39 | XIAO underside SMD Pad | JTAG "MTDS" | JTAG interface / Bi-stable GPIO | JTAG debug clock pin. Can be used as general-purpose GPIO if debugging is disabled. |
| **MTDO** | GPIO 40 | XIAO underside SMD Pad | JTAG "MTDO" | JTAG interface / Bi-stable GPIO | JTAG debug data out pin. Can be used as general-purpose GPIO if debugging is disabled. |
| **MTDI** | GPIO 41 | XIAO underside SMD Pad | JTAG "MTDI" | JTAG interface / Bi-stable GPIO | JTAG debug data in pin. Can be used as general-purpose GPIO if debugging is disabled. |
| **MTMS** | GPIO 42 | XIAO underside SMD Pad | JTAG "MTMS" | JTAG interface / Bi-stable GPIO | JTAG debug mode select pin. Can be used as general-purpose GPIO if debugging is disabled. |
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
The PCM5102A converts the digital audio stream to analog. Because I2S has been relocated to unshared pins, you can connect directly to D5, D6, and D7.

*   **VCC** -> **5V** (from Buck Converter Vout+)
*   **GND** -> **GND** (System Ground)
*   **BCK** -> **D5** of XIAO
*   **LCK** -> **D7** of XIAO
*   **DIN** -> **D6** of XIAO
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
*   **MUTE / SD / EN** -> Connect to **D9** of XIAO via a **1 kOhm series resistor**.
    *   *Note: Pin D9 (GPIO 8) acts as a triple-function line. When the ESP32 is asleep or idle, it drives D9 LOW to mute the amplifier. During audio playback, it sets D9 to high-impedance INPUT mode, allowing the TPA board's internal 100k pull-up (combined with an external 22k pull-down) to pull the SD pin to ~2.16V (unmuting it) and reads the scaled analog voltage to measure battery levels. During short SPI transactions, the toggling MISO data is smoothed by the TPA's internal soft-start filter capacitor, keeping the amplifier silent.*
*   **OUT+** / **OUT-** -> Connect directly to the **Visaton FR 8 WP Speaker** terminals.

### E. SX1262 LoRa Module (Wio Shield)
The Semtech SX1262 transceiver resides on the Wio expansion shield. The connections are pre-wired through the underside Board-to-Board (B2B) connector of the stacked XIAO module, freeing the side headers.
| Signal Type | Pin Name | XIAO Pin (GPIO) | Direction / Description |
| :--- | :--- | :--- | :--- |
| **SPI Bus** | **SCK** | D8 (GPIO 7) | **Output (Master):** SPI Clock, driven actively by the ESP32 up to 16 MHz. |
| **SPI Bus** | **MISO** | D9 (GPIO 8) | **Input (Master):** SPI Master In Slave Out. Shared line (MISO / Mute / Vbat telemetry). Tri-stated by SX1262 when NSS is HIGH. |
| **SPI Bus** | **MOSI** | D10 (GPIO 9) | **Output (Master):** SPI Master Out Slave In, driven actively by the ESP32. |
| **Control** | **NSS** | D3 (GPIO 4) | **Output:** Active-LOW SPI Chip Select, driven by the ESP32-S3 to select the SX1262. |
| **Control** | **RST** | D2 (GPIO 3) | **Output:** Active-LOW hardware Reset. Dedicated line (no longer shared with amplifier mute). |
| **Control** | **BUSY** | D1 (GPIO 2) | **Input:** Busy indicator from the SX1262. ESP32 must wait for BUSY to go LOW before sending commands. |
| **Control** | **DIO1** | D0 (GPIO 1) | **Input:** Multi-purpose interrupt (RX/TX done, timeout, etc.). Triggers wake-up from light sleep. |
| **RF Switch** | **RF_SW** | D4 (GPIO 5) | **Output:** Enables VDD for the PE4259 RF switch when HIGH. Set LOW during sleep to minimize leakage. |
| **RF Switch** | **DIO2** | Pre-wired (Internal) | Configured via firmware (`setDio2AsRfSwitch(true)`) to dynamically toggle between RX and TX modes. |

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
    XIAO -- "D7 (GPIO 44) - LRCK" --> DAC
    XIAO -- "D6 (GPIO 43) - DIN" --> DAC
    
    %% Triple-Use Line (SPI MISO / Mute / Vbat)
    XIAO -- "D9 (GPIO 8) - MISO/SD" --> R_iso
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

## 8. D9 Triple-Function Pin Control Strategy

To prevent hardware conflicts and digital noise coupling into the audio path, the ESP32-S3 coordinates the electrical state of **D9 (GPIO 8)** across four operational modes:

| Mode / System State | D9 Pin Configuration | TPA311x Mute Status | SX1262 MISO Status | Description / Notes |
| :--- | :--- | :--- | :--- | :--- |
| **A. Sleep / Idle** | `OUTPUT` driven `LOW` (0V) | Muted (0.11V on SD pin) | Tri-stated (NSS is HIGH) | Low-power sleep. Amplifier is silenced. The SX1262 MISO is disconnected and ignores the LOW level. |
| **B. LoRa Active Sync** | `INPUT` (High-Impedance) | Muted (RC filter smoothed) | Actively Driving | Short (under 1ms) SPI packets read from LoRa. High-speed MISO toggling is filtered by the TPA's internal capacitor and does not unmute the Amp. |
| **C. Audio Playback** | `INPUT` (High-Impedance) | Unmuted (~2.16V on SD pin) | Tri-stated (NSS is HIGH) | Playback active. TPA is unmuted via the 100k/22k divider. The ESP32's internal ADC1_CH7 reads the voltage to measure battery level. |
| **D. Audio Playback End** | `OUTPUT` driven `LOW` (0V) | Muted (0.11V on SD pin) | Tri-stated (NSS is HIGH) | System transitions back to standby, silencing the speaker before sleep. |

### Software Transition Logic:
1. **SPI wrapper:** Every call to the `RadioLib` SPI bus is wrapped. The pin is switched to `INPUT` just before SPI transfers, and immediately switched back to `OUTPUT` `LOW` when the transaction finishes.
2. **ADC wrapper:** Battery measurements are only executed during Audio Playback (`ampIsUnmuted == true`), ensuring the ADC does not sample the pin when held LOW.
