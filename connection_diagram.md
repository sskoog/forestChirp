# forestChirp Node Connection Diagram & Assembly Guide

This document provides a comprehensive connection diagram and pin-mapping guide for assembling a single **forestChirp** audio node.

---

## 1. System Overview & Stacked Connection

The core of each node is the **Seeed Studio XIAO ESP32-S3** plugged directly into the **Wio-SX1262 LoRa expansion board** via the Board-to-Board (B2B) connector on the underside of the XIAO.
*   **LoRa Control Lines (NSS, DIO1, NRST, BUSY)** and the **SPI Bus (SCK, MISO, MOSI)** are pre-wired through this underside B2B connector. No manual wiring is required for the radio module itself.
*   The **left and right pin headers** on the top side of the XIAO remain completely open and accessible for plugging in female Dupont wires.

### 🚀 Decoupled Pin Design & Potentiometer Reuse
By using Dupont wires directly to the XIAO headers, we have moved the I2S DAC pins away from the shared programming UART pins (D6 and D7) to eliminate capacitive loading and clock skew:
*   **LoRa SPI Pins (D8, D9, D10):** Since the LoRa module is disabled/sleeping in this configuration, these pins are reused as external header connections.
*   **I2S DAC Bus:** Routed to **D4 (BCLK)**, **D10 (LRCK)**, and **D9 (DIN)**.
*   **Potentiometers:** Wiper outputs are connected to **D1** (DSP Mode pot) and **D8** (Volume pot).
*   **Virtual 3.3V:** Provided by **D6** (configured as OUTPUT HIGH) to simplify wiring the pots. **D7** remains completely unused and free.

---

## 2. Pin Mapping Table

| XIAO ESP32-S3 Pin | ESP32-S3 GPIO | Function / Role | Connected to Module / Pin |
| :--- | :--- | :--- | :--- |
| **D0** | GPIO 1 | Battery ADC Input | Resistor Divider Midpoint ($R_1$ / $R_2$) & Capacitor $C_1$ |
| **D1** | GPIO 2 | Potentiometer 1 Wiper | Freq / DSP Mode Selection Potentiometer Wiper |
| **D2** | GPIO 3 | Amplifier Shutdown (`SD`) | TPA3118 Amp `SD` (or `MUTE` / `EN`) |
| **D3** | GPIO 4 | Push Button Input | Push Button Switch (Terminal 1) |
| **D4** | GPIO 5 | I2S BCLK | PCM5102A DAC **BCK** |
| **D5** | GPIO 6 | Status LED Output | Push Button LED Anode (+) via $R_{LED}$ resistor |
| **D6** | GPIO 43 | Potentiometers VCC (3.3V) | Volume and DSP Mode Potentiometers VCC High Leg |
| **D7** | GPIO 44 | Unused | *Leave header pin empty (previously LRCK)* |
| **D8** | GPIO 7 | Potentiometer 2 Wiper | Volume Selection Potentiometer Wiper (formerly LoRa SCK) |
| **D9** | GPIO 8 | I2S DOUT | PCM5102A DAC **DIN** (formerly LoRa MISO) |
| **D10** | GPIO 9 | I2S LRCK | PCM5102A DAC **LCK** (formerly LoRa MOSI) |
| **5V** | — | 5V Power Output/Input | DC-DC Buck Converter **Vout+** & DAC **VCC** |
| **GND** | — | System Ground | Common Ground Rail (Buck Vout-, DAC GND, Amp GND, Pot Low Legs, LED Cathode, Battery Divider $R_2$, Button Terminal 2) |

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
  | TPA3118 | <-------------------------------------------> | TPA3118 |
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
       |          |                       |                      |          |                    |
       v          v                       v                      v          v                    v
  +----+----+ +---+----+             +----+----+            +----+----+ +---+----+          +----+----+
  | XIAO 5V | | DAC    |             | Battery |            | XIAO    | | DAC    |          | Battery |
  |   Pin   | | VCC    |             | Divider |            |   GND   | | GND    |          | Divider |
  +---------+ +--------+             | R1 (1M) |            +---------+ +--------+          | R2 (220k|
                                     +---------+                                            +----+----+
                                                                                                 |
                                                                                            (System GND)
```

---

## 4. Module-by-Module Connection Details

### A. PCM5102A I2S DAC Module
The PCM5102A converts the digital audio stream to analog. Because I2S has been relocated to unshared pins, you can connect directly to D4, D5, and D6.

*   **VCC** -> **5V** (from Buck Converter Vout+)
*   **GND** -> **GND** (System Ground)
*   **BCK** -> **D4** of XIAO
*   **LCK** -> **D10** of XIAO
*   **DIN** -> **D9** of XIAO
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
> **Power Supply Constraint:** The TPA3118 amplifier requires a **minimum supply of 7.5V** to function. It will remain completely silent if powered by a 5V source or directly from the ESP32's USB power. Tie VCC directly to the battery rail (11.1V - 12.6V).

*   **VCC / PVCC** -> **+12V** (direct from battery, minimum 7.5V required)
*   **GND** -> **GND** (Power Ground)
*   **IN+** -> **L-OUT** (from DAC)
*   **IN-** -> **AGND** (from DAC)
*   **MUTE / SD / EN** -> **D3** of XIAO
    *   *Note: In the firmware, pulling D3 HIGH enables the amplifier, and pulling D3 LOW mutes it. **D3 (GPIO 4) is held LOW during deep sleep** via hardware pad hold registers. This prevents the pin from floating, which would otherwise turn the amplifier back on and cause loud static/noise while the chip is asleep.*
*   **OUT+** / **OUT-** -> Connect directly to the **Visaton FR 8 WP Speaker** terminals.

### C. Battery Voltage Divider
Since the battery voltage exceeds the ESP32-S3's ADC limit (max ~3.1V under the code's 11dB attenuation setting), a high-impedance divider scales the voltage by a factor of $\approx 4.30$.

1.  Connect one end of a **330k Ohm resistor ($R_1$)** to the **+12V Battery Rail**.
2.  Connect the other end of $R_1$ to **D0** on the XIAO.
3.  Connect one end of a **100k Ohm resistor ($R_2$)** to **D0** on the XIAO.
4.  Connect the other end of $R_2$ to **GND**.
5.  Connect a **0.1 uF ceramic capacitor ($C_1$)** in parallel with $R_2$ (one lead to **D0**, one lead to **GND**).

> [!TIP]
> The $0.1\text{ }\mu\text{F}$ capacitor is essential. Because $R_1$ is very large (1M Ohm), the high input impedance of the ADC sample-and-hold circuit would otherwise cause reading errors. The capacitor acts as a charge reservoir to ensure stable analog readings.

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

    subgraph Mon [Battery Monitor]
        R1[Resistor R1<br>1M Ohm]:::power
        R2[Resistor R2<br>220k Ohm]:::power
        C1[Capacitor C1<br>0.1uF]:::power
    end

    subgraph Aud [Audio Output Pipeline]
        DAC[PCM5102A I2S DAC]:::module
        Amp[TPA3118 Amp]:::module
        Spk((Visaton Speaker)):::audio
    end

    %% Wiring Connections
    Batt -- "12V (BAT+)" --> Amp
    Batt -- "12V (BAT+)" --> Buck
    Batt -- "12V (BAT+)" --> R1
    
    R1 --- R2
    R2 --- GND[System GND]
    C1 --- R2
    R1 & R2 & C1 ===|Midpoint| XIAO_D0[D0 / GPIO 1]:::signal
    
    Buck -- "5V Vout+" --> XIAO
    Buck -- "5V Vout+" --> DAC
    
    %% Audio Pins (Decoupled)
    XIAO -- "D4 (GPIO 5) - BCLK" --> DAC
    XIAO -- "D10 (GPIO 9) - LRCK" --> DAC
    XIAO -- "D9 (GPIO 8) - DIN" --> DAC
    
    %% Mute Control
    XIAO -- "D2 (GPIO 3) - SD" --> Amp
    
    %% Audio signals
    DAC -- "L-OUT" --> Amp
    DAC -- "AGND" --> Amp
    Amp -- "OUT+ / OUT-" --> Spk
    
    %% UI Signals
    XIAO -- "D3 (GPIO 4)" --> Btn
    XIAO -- "D5 (GPIO 6) -> Resistor" --> LED
    
    %% Potentiometers
    XIAO -- "D1 (GPIO 2) -> Wiper" --> Pot1[DSP Mode Pot]
    XIAO -- "D8 (GPIO 7) -> Wiper" --> Pot2[Volume Pot]
    XIAO -- "D6 (GPIO 43) -> VCC" --> Pot1 & Pot2
    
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
```
