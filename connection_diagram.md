# forestChirp Node Connection Diagram & Assembly Guide

This document provides a comprehensive connection diagram and pin-mapping guide for assembling a single **forestChirp** audio node.

---

## 1. System Overview & Stacked Connection

The core of each node is the **Seeed Studio XIAO ESP32-S3** plugged directly into the **Wio-SX1262 LoRa expansion board** via the Board-to-Board (B2B) connector on the underside of the XIAO.
*   **LoRa Control Lines (NSS, DIO1, NRST, BUSY)** and the **SPI Bus (SCK, MISO, MOSI)** are pre-wired through this underside B2B connector. No manual wiring is required for the radio module itself.
*   The **left and right pin headers** on the top side of the XIAO remain completely open and accessible for plugging in female Dupont wires.

### 🚀 Decoupled Pin Design & Dual-Use Telemetry
By using Dupont wires directly to the XIAO headers, we have optimized the pin assignments to keep the SPI bus fully reserved for LoRa:
*   **LoRa SPI Pins (D8, D9, D10):** These pins are fully reserved for the SX1262 LoRa SPI interface to allow enabling LoRa in the future. They are not connected to any audio components or potentiometers.
*   **Dual-Use Control & Telemetry (D2 / GPIO 3):** Pin D2 is configured for dual-use. When the ESP32 actively drives the pin LOW, it forces the amplifier into standby (mute) for low-power sleep. When the pin is configured as a high-impedance INPUT (floating), the external 22k resistor to Ground combined with the amplifier module's internal 100k pull-up enables the amplifier and scales the 12V battery rail to a safe level (~2.15V to 2.65V) for the ESP32's ADC (on channel ADC1_CH2).
*   **I2S DAC Bus:** Routed to **D4 (BCLK)**, **D7 (LRCK)**, and **D6 (DIN)**. This avoids any overlap with the LoRa SPI bus.
*   **Potentiometers:** Wiper outputs are connected to **D1** (DSP Mode pot) and **D0** (Volume pot).
*   **Hardware 3.3V Rail:** The potentiometer high legs are connected directly to the physical 3.3V header pin on the XIAO rather than using a GPIO virtual VCC, saving an extra pin.

---

## 2. Pin Mapping Table

| XIAO ESP32-S3 Pin | ESP32-S3 GPIO | Function / Role | Connected to Module / Pin |
| :--- | :--- | :--- | :--- |
| **D0** | GPIO 1 | LoRa DIO1 | Pre-wired internally to SX1262 **DIO1** (Packet interrupt / Sleep Wakeup) |
| **D1** | GPIO 2 | LoRa BUSY | Pre-wired internally to SX1262 **BUSY** (Modem status indicator) |
| **D2** | GPIO 3 | Telemetry / Reset / SD | Shared line: SX1262 **RST** and TPA311x Amp `SD` Pin via R26 (1k). Actively driven LOW to shutdown/mute and reset LoRa. Configured as high-impedance INPUT to unmute Amp and read Battery ADC. |
| **D3** | GPIO 4 | LoRa NSS | Pre-wired internally to SX1262 **NSS** (SPI Chip Select) |
| **D4** | GPIO 5 | LoRa RF_SW | Pre-wired internally to PE4259 **RF_SW VDD** (Antenna switch power gate) |
| **D5** | GPIO 6 | I2S BCLK | PCM5102A DAC **BCK** (I2S Clock) |
| **D6** | GPIO 43 | I2S DOUT | PCM5102A DAC **DIN** (I2S Data) |
| **D7** | GPIO 44 | I2S LRCK | PCM5102A DAC **LCK** (I2S Word Select) |
| **D8** | GPIO 7 | LoRa SPI SCK | Pre-wired internally to SX1262 **SCK** (SPI Clock) |
| **D9** | GPIO 8 | LoRa SPI MISO | Pre-wired internally to SX1262 **MISO** (SPI Master In Slave Out) |
| **D10** | GPIO 9 | LoRa SPI MOSI | Pre-wired internally to SX1262 **MOSI** (SPI Master Out Slave In) |
| **GPIO 21** (Internal) | GPIO 21 | User Button | Onboard Wio-SX1262 active-LOW button (Manual triggers / Mode cycles) |
| **GPIO 48** (Internal) | GPIO 48 | Status LED | Onboard Wio-SX1262 green LED (Visual alerts / Status checks) |
| **5V** | — | 5V Power Output/Input | DC-DC Buck Converter **Vout+** & DAC **VCC** |
| **GND** | — | System Ground | Common Ground Rail (Buck Vout-, DAC GND, Amp GND, External 22k Pulldown, Button Terminal 2) |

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
The PCM5102A converts the digital audio stream to analog. Because I2S has been relocated to unshared pins, you can connect directly to D4, D6, and D7.

*   **VCC** -> **5V** (from Buck Converter Vout+)
*   **GND** -> **GND** (System Ground)
*   **BCK** -> **D4** of XIAO
*   **LCK** -> **D7** of XIAO
*   **DIN** -> **D6** of XIAO
*   **SCK** -> **GND** (Analog System Clock: **Must be connected to GND** to trigger the internal PLL for generating SCK from BCK. If left floating, the DAC will not output audio!)

> [!IMPORTANT]
> **Solder Jumpers on the back of the PCM5102A board:**
> Common purple breakout boards (GY-PCM5102) have four solder jumpers on the back. Ensure they are configured as follows (typically by bridging the pads to the ground side, marked 'L' or GND):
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
*   **MUTE / SD / EN** -> **D2** of XIAO
    *   *Note: D2 (GPIO 3) is a dual-use pin. To sleep/mute the amplifier, the ESP32 sets D2 as OUTPUT LOW. To play/unmute, the ESP32 sets D2 to high-impedance INPUT mode. In this input mode, the TPA board's internal 100k pull-up enables the chip and acts as our battery sensing line. During deep sleep, D2 is held LOW via RTC pad hold registers to keep the amplifier off and prevent noise.*
*   **OUT+** / **OUT-** -> Connect directly to the **Visaton FR 8 WP Speaker** terminals.

### C. Dual-Use Telemetry Resistor
To monitor the 12V battery voltage without a separate divider or GPIO pin, we connect a pull-down resistor to the MUTE header pin:

1.  Connect one end of a **22k Ohm resistor ($R_{\text{ext}}$)** to **Pin 1 of the TPA MUTE/SD header** (connected to **D2** of the XIAO).
2.  Connect the other end of $R_{\text{ext}}$ to **GND**.

> [!TIP]
> The internal $100\text{ k}\Omega$ pull-up resistor ($R_{23}$) and $1\text{ k}\Omega$ series resistor ($R_{26}$) on the TPA board combine with this external $22\text{ k}\Omega$ resistor to form a divider with a **5.5909 ratio**. When the ESP32 un-mutes the pin (by setting it to high-impedance INPUT mode), the divider pulls the SD pin to ~2.2V (waking the amplifier) and the ESP32 measures the scaled analog voltage via channel ADC1_CH2.

### D. Push Button & Status LED
The push button with a built-in status LED provides manual playback triggers and visual battery status checks.

*   **Button Switch Contacts:**
    *   Terminal 1 -> **D3** of XIAO (configured as `INPUT_PULLUP` in code)
    *   Terminal 2 -> **GND** (System Ground)
*   **Status LED Contacts:**
    *   Anode (+) -> **D5** of XIAO **through a 220–330 Ohm current-limiting resistor**.
    *   Cathode (-) -> **GND** (System Ground)

> [!WARNING]
> Do not connect the LED anode directly to D7 without a resistor unless the button datasheet explicitly specifies a built-in resistor for 3.3V operation. Running a bare LED directly from a GPIO pin can burn out both the LED and the ESP32-S3 pin.

### E. SX1262 LoRa Module (Wio Shield)
The Semtech SX1262 transceiver resides on the Wio expansion shield. The connections are pre-wired through the underside Board-to-Board (B2B) connector of the stacked XIAO module, freeing the side headers.

*   **SPI Data Bus (High-Speed Communications):**
    *   **SCK** (SPI Clock) -> **D8 (GPIO 7)**: Driven actively by the ESP32 (Master) up to 16 MHz.
    *   **MISO** (Master In Slave Out) -> **D9 (GPIO 8)**: Driven actively by the SX1262 (Slave) when NSS is LOW.
    *   **MOSI** (Master Out Slave In) -> **D10 (GPIO 9)**: Driven actively by the ESP32 (Master).
*   **Control & Handshake Lines:**
    *   **NSS** (Chip Select) -> **D3 (GPIO 4)**: Active-LOW line driven by the ESP32-S3 to select the SX1262 for SPI transactions.
    *   **RST** (Radio Reset) -> **D2 (GPIO 3)**: Active-LOW reset line driven by the ESP32-S3 to reset the LoRa hardware. Shared with the amplifier mute circuit.
    *   **BUSY** (Busy Indicator) -> **D1 (GPIO 2)**: Driven actively HIGH by the SX1262 when executing internal tasks. Read as INPUT by the ESP32. SPI commands must wait until BUSY goes LOW.
    *   **DIO1** (Interrupt Output) -> **D0 (GPIO 1)**: Driven actively HIGH by the SX1262 when an event occurs (e.g. packet received, packet sent, or preamble detected). Read as INPUT by the ESP32 to trigger interrupts or wake up the CPU from light sleep.
*   **RF Signal Path Switching:**
    *   **RF_SW** (RF Switch Enable) -> **D4 (GPIO 5)**: Driven actively HIGH by the ESP32-S3 to supply VDD to the PE4259 RF Switch chip. Powering it down (LOW) isolates the antenna and cuts leakage currents during deep sleep.
    *   **DIO2** (Internal Routing) -> Pre-wired on the shield. Configured in software (`setDio2AsRfSwitch(true)`) to let the SX1262 toggle the antenna connection dynamically between RX and TX mode.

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

    subgraph UI [User Interface]
        Btn[Push Button<br>Active-LOW]:::module
        LED[Status LED<br>Active-HIGH]:::module
    end

    subgraph Mon [Telemetry Divider]
        R_ext[Resistor R_ext<br>22k Ohm]:::power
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
    
    %% Audio Pins (Decoupled)
    XIAO -- "D4 (GPIO 5) - BCLK" --> DAC
    XIAO -- "D7 (GPIO 44) - LRCK" --> DAC
    XIAO -- "D6 (GPIO 43) - DIN" --> DAC
    
    %% Mute Control & Battery Telemetry (Dual-Use)
    XIAO -- "D2 (GPIO 3) - SD / Telemetry" --> Amp
    Amp --- R_ext
    R_ext --- GND[System GND]
    
    %% Audio signals
    DAC -- "L-OUT" --> Amp
    DAC -- "AGND" --> Amp
    Amp -- "OUT+ / OUT-" --> Spk
    
    %% UI Signals
    XIAO -- "D3 (GPIO 4)" --> Btn
    XIAO -- "D5 (GPIO 6) -> Resistor" --> LED
    
    %% Potentiometers
    XIAO -- "D1 (GPIO 2) -> Wiper" --> Pot1[DSP Mode Pot]
    XIAO -- "D0 (GPIO 1) -> Wiper" --> Pot2[Volume Pot]
    Power3V3[3.3V Pin] --> Pot1 & Pot2
    
    %% Common GNDs
    Batt -.-> GND
    Buck -.-> GND
    XIAO -.-> GND
    DAC -.-> GND
    Amp -.-> GND
    LED -.-> GND
    Btn -.-> GND
    Pot1 & Pot2 -.-> GND
    
    class Batt,Buck power;
    class XIAO,Btn,LED,DAC,Amp module;
    class Spk audio;
    class Pot1,Pot2 module;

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
