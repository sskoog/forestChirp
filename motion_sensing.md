# forestChirp: Interactive Motion & Presence Sensing Plan

This document outlines the research, analysis, and implementation plan for integrating a **24GHz mmWave radar sensor** into the **forestChirp** audio nodes. The goal is to make audio playback interactive by measuring the presence, distance, speed, and movement of nearby humans and dynamically modifying audio parameters (playback selection, DSP effects, volume gain, etc.).

---

## 1. Project Requirements & Design Constraints

To successfully integrate a radar sensor into the existing forestChirp node architecture, the sensor must satisfy the following constraints:

1. **Enclosure Penetration**: The sensor must be installed *inside* the waterproof **75 mm PP/PE plastic wastewater pipes** (see [enclosure_volume_estimation.md](file:///c:/Git_forestChirp/enclosure_volume_estimation.md)) and detect humans through the pipe's plastic walls (1.8 mm to 2.6 mm thick) without degrading the IP rating.
2. **Electrical Interface**: The Seeed Studio XIAO ESP32-S3 has a very compact pinout. With DAC, Amp Mute, status LED, push button, and LoRa stacked via the underside B2B connector, we have a **maximum of 2 GPIO pins** to spare (specifically **D0** and **D1**, which are currently allocated to optional potentiometers).
3. **Power Consumption**: The nodes run on a 3S 18650 battery pack (11.1V - 12.6V). Because radar modules draw significant continuous current, we must design a power-gating or duty-cycling mechanism to prevent rapid battery drain.
4. **Interactive Capabilities**: We want to support basic presence detection (on/off) or advanced spatial mapping (tracking target coordinates, speed, and direction) to map to audio DSP effects.

---

## 2. RF Propagation through PE/PP Wastewater Pipes

At **24 GHz**, electromagnetic waves have a free-space wavelength ($\lambda_0$) of approximately **12.5 mm**. 
* **Material Transparency**: Polyethylene (PE) and Polypropylene (PP) are **Low Surface Energy (LSE)** plastics with a low dielectric constant ($\varepsilon_r \approx 2.2 - 2.3$) and an extremely low loss tangent ($\tan \delta \approx 0.0002$). 
* **Attenuation**: A 1.8 mm to 2.6 mm PP/PE wall is much thinner than the wavelength (approx. $0.15\lambda$ to $0.2\lambda$). Attenuation of the 24 GHz signal passing through this wall is negligible (typically **< 0.5 dB** insertion loss). 
* **Reflections**: To minimize standing wave reflections at the air-plastic interface, the radar module's antenna face should be placed **flat and close against the inner wall** of the pipe (ideally $< 2\text{ mm}$ gap or touching).
* **Clear Path**: No metal components (screws, battery holder, wires) or the Visaton speaker's metallic driver assembly should be placed directly in front of the radar antenna's Field of View (FOV).
* **Water Warning**: Water is a strong absorber/reflector of 24 GHz waves. Condensation or rainwater buildup on the outside of the pipe will block the radar. The pipe must be mounted vertically or tilted so that water runs off the sensing face.

---

## 3. Analysis of AliExpress Radar Modules

Here is a detailed analysis of the modules provided in the AliExpress links:

### 1. HLK-LD2410 / LD2410B / LD2410C (Hi-Link)
* **AliExpress Items**: [1005006153951413](https://www.aliexpress.com/item/1005006153951413.html), [1005010359640337](https://www.aliexpress.com/item/1005010359640337.html) (C version)
* **Presence Detection Suitability**: Excellent. FMCW design. Detects moving humans up to 6m, and static/stationary humans (breathing/micro-motions) up to 5m. FOV is $\pm60^\circ$.
* **Electrical Interface**: 
  * **GPIO Mode (1 pin)**: `OUT` pin goes HIGH (3.3V) on presence, LOW when unoccupied.
  * **UART Mode (2 pins)**: `TX` and `RX` pins (default 256,000 bps) to read raw distance, moving/static target states, and energy gates.
  * **BLE (Bluetooth)**: The "B" and "C" variants include Bluetooth, enabling parameters (gate sensitivity, delay, range) to be adjusted wirelessly using the *HLKRadarTool* smartphone app, even after sealing inside the pipe.
* **Power Consumption**: 
  * **Operating Voltage**: 5V DC (accepts 4.5V - 5.5V).
  * **Current Draw**: ~80mA average, with peaks up to 200mA.
  * **Sleep Mode**: No hardware sleep mode.
* **Advanced Functions**: Configurable sensitivity thresholds for 8 individual "distance gates" (0.75m per gate) to filter out background noise (wind blowing leaves, water flow). No spatial coordinates or angle tracking.

### 2. HLK-LD2412 (Hi-Link)
* **AliExpress Item**: [1005007757313672](https://www.aliexpress.com/item/1005007757313672.html)
* **Presence Detection Suitability**: High. Upgraded successor to the LD2410. Extends range up to 9m. Wider FOV of $\pm75^\circ$. Improved stationary detection algorithms.
* **Electrical Interface**: 
  * **GPIO Mode (1 pin)**: `OUT` pin (3.3V active HIGH).
  * **UART Mode (2 pins)**: `TX` and `RX` pins (default 115,200 bps).
  * **BLE**: Wirelessly configurable via Bluetooth app.
* **Power Consumption**:
  * **Operating Voltage**: Dual support for 5V or 3.3V (do not power both).
  * **Current Draw**: ~90mA average, peaks $>200\text{mA}$.
  * **Sleep Mode**: No hardware sleep mode.
* **Advanced Functions**: Range gate configurations (up to 13 gates of 0.75m). Built-in light-sensitive resistor auxiliary control. No angle/coordinate tracking.

### 3. HLK-LD2420 (Hi-Link)
* **AliExpress Item**: [1005008795345788](https://www.aliexpress.com/item/1005008795345788.html)
* **Presence Detection Suitability**: High. Compact footprint. Range up to 8m (moving) and 5m (static presence). FOV of $\pm60^\circ$.
* **Electrical Interface**:
  * **GPIO Mode (1 pin)**: Digital presence output.
  * **UART Mode (2 pins)**: `TX`/`RX` communication (default 115,200 bps or 256,000 bps depending on firmware).
* **Power Consumption**:
  * **Operating Voltage**: **3.0V - 3.6V (3.3V typical)**. 
  * **Current Draw**: **~50mA average**. This is significantly more battery-friendly than the LD2410 (~80mA) and LD2412 (~90mA).
  * **Sleep Mode**: No hardware sleep mode.
* **Advanced Functions**: Configurable distance gates and sensitivity. Low profile SMD packaging makes it easy to mount on custom PCBs.

### 4. HLK-LD2450 (Hi-Link)
* **AliExpress Item**: [1005005869991951](https://www.aliexpress.com/item/1005005869991951.html)
* **Presence Detection Suitability**: High. Maximum range of 6m. FOV is $\pm60^\circ$ horizontal and $\pm35^\circ$ vertical.
* **Electrical Interface**:
  * **UART Mode (2 pins)**: **Requires TX/RX connection** (default 256,000 bps) to parse tracking data. **Does NOT have a simple digital GPIO output pin.**
  * **BLE**: Supports Bluetooth wireless config.
* **Power Consumption**:
  * **Operating Voltage**: 5V DC.
  * **Current Draw**: ~60mA to 120mA (typ. ~90mA). Very power-hungry for battery configurations.
  * **Sleep Mode**: No hardware sleep mode.
* **Advanced Functions**: **2D Multi-Target Tracking**. Tracks up to **3 targets simultaneously**, reporting the real-time **X and Y coordinates (in mm), speed (in cm/s), and distance** of each target. This enables advanced interactive audio spatialization.

### 5. HLK-LD2453 (Hi-Link)
* **Presence Detection Suitability**: High. Maximum range of 6m. Narrower FOV of $\pm40^\circ$ horizontal and $\pm30^\circ$ vertical.
* **Electrical Interface**:
  * **UART Mode (2 pins)**: **Requires TX/RX connection** (default 256,000 bps). No simple digital GPIO pin.
* **Power Consumption**:
  * **Operating Voltage**: **3.3V DC**.
  * **Current Draw**: **~76mA average**. More power-efficient tracking than the LD2450 due to 3.3V core.
  * **Sleep Mode**: No hardware sleep mode.
* **Advanced Functions**: **2D Multi-Target Tracking** for up to **3 targets simultaneously** (reports distance, angle, and speed). Features an extremely slim footprint (7 mm x 30 mm), making it highly suitable for narrow spatial constraints.

### 6. HLK-LD2454 (Hi-Link)
* **Presence Detection Suitability**: High. Maximum range of 8m. Wide FOV of $\pm60^\circ$ horizontal and $\pm30^\circ$ vertical.
* **Electrical Interface**:
  * **UART Mode (2 pins)**: **Requires TX/RX connection** (default 256,000 bps). No simple digital GPIO pin.
  * **BLE**: Supports Bluetooth wireless config.
* **Power Consumption**:
  * **Operating Voltage**: 5V DC.
  * **Current Draw**: **~50mA average**. Exceptionally low power consumption for a 1T2R multi-target tracking radar module, making it much more battery-friendly than the LD2450 (~90mA).
  * **Sleep Mode**: No hardware sleep mode.
* **Advanced Functions**: **2D Multi-Target Tracking** for up to **3 targets simultaneously** (reports distance, angle, and speed). Features a 34 mm x 15 mm footprint.

### 7. HLK-LD2402 (Hi-Link)
* **AliExpress Item**: [1005008590099944](https://www.aliexpress.com/item/1005008590099944.html)
* **Presence Detection Suitability**: Moderate. Max range: 10m (moving), 6m (micro-motion), 5m (static).
* **Electrical Interface**:
  * **GPIO Mode (1 pin)**: Simple output.
  * **UART Mode (2 pins)**: TX/RX for configuration (default 115,200 bps).
* **Power Consumption**:
  * **Operating Voltage**: 3.3V typical (supports 3.0V - 3.6V).
  * **Current Draw**: ~50mA average. Low power draw.
  * **Sleep Mode**: No hardware sleep mode.
* **Advanced Functions**: Simple presence sensing. Configurable unattended report delay. No target tracking coordinates.

### 8. RD-01 (Ai-Thinker)
* **AliExpress Item**: [1005005525481228](https://www.aliexpress.com/item/1005005525481228.html)
* **Presence Detection Suitability**: Moderate. Max range 5m. FOV $\pm60^\circ$.
* **Electrical Interface**:
  * **GPIO Mode (1 pin)**: Presence indicator pin.
  * **UART Mode (2 pins)**: TX/RX (default 115,200 bps).
  * **Onboard SOC (BL602)**: Includes Wi-Fi and BLE stack directly on the sensor module.
* **Power Consumption**:
  * **Operating Voltage**: 3.0V - 3.6V (3.3V typical).
  * **Current Draw**: **Requires $\geq500\text{mA}$ peak capacity** due to Wi-Fi/BLE power bursts. Average current is highly variable but generally high.
  * **Sleep Mode**: Supports low-power states, but Wi-Fi startup latency is high.
* **Advanced Functions**: Wi-Fi/BLE transmission from the sensor itself. Overkill and too power-hungry for our setup where the ESP32-S3 already handles LoRa.

### 9. RD-03D (Ai-Thinker)
* **AliExpress Item**: [1005006242245325](https://www.aliexpress.com/item/1005006242245325.html)
* **Presence Detection Suitability**: Moderate. Range up to 8m (moving targets). FOV $\pm60^\circ$ horizontal, $\pm30^\circ$ vertical. **Cannot reliably detect stationary humans** (only detects motion).
* **Electrical Interface**:
  * **UART Mode (2 pins)**: TX/RX (default 256,000 bps). **No simple GPIO output pin.**
* **Power Consumption**:
  * **Operating Voltage**: 5V DC.
  * **Current Draw**: ~92mA average, up to 150mA peaks.
  * **Sleep Mode**: No hardware sleep mode.
* **Advanced Functions**: **Multi-target motion tracking** (distance, speed, direction). Unlike the LD2450, it is based on a different transceiver (S5KM312CL) and lacks stationary/micro-motion presence algorithms.

---

## 4. Comparative Technical Matrix

| Module | Primary Radar Tech | Operating Voltage | Typ. Current (mA) | Interface | Max Range (m) | FOV (H/V) | Static Presence | Target Tracking | Bluetooth App |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :---: | :---: | :---: |
| **LD2410B** | 24GHz FMCW | 5V | ~80 mA | UART + GPIO | 6 m | $\pm60^\circ$ / $\pm60^\circ$ | Yes | No | Yes |
| **LD2410C** | 24GHz FMCW | 5V | ~80 mA | UART + GPIO | 6 m | $\pm60^\circ$ / $\pm60^\circ$ | Yes | No | Yes |
| **LD2410D** | 24GHz FMCW | 5V | ~80 mA | UART + GPIO | 10 m | $\pm60^\circ$ / $\pm60^\circ$ | Yes | No | No |
| **LD2450** | 24GHz FMCW 1T2R | 5V | ~90 mA | **UART Only** | 6 m | $\pm60^\circ$ / $\pm35^\circ$ | Yes | **Yes (3 targets)** | Yes |
| **LD2453** | 24GHz FMCW 1T2R | **3.3V** | ~76 mA | **UART Only** | 6 m | $\pm40^\circ$ / $\pm30^\circ$ | Yes | **Yes (3 targets)** | No |
| **LD2454** | 24GHz FMCW 1T2R | 5V | **~50 mA** | **UART Only** | 8 m | $\pm60^\circ$ / $\pm30^\circ$ | Yes | **Yes (3 targets)** | Yes |
| **LD2452** | 24GHz FMCW 1T2R | 3.3V - 5V | ~126 mA | **UART Only** | 6 m | $\pm60^\circ$ / $\pm30^\circ$ | Yes | **Yes (3 targets)** | Yes |
| **LD2451** | 24GHz FMCW (Vehicle) | 5V | ~107 mA | UART + GPIO | **100 m** | $\pm20^\circ$ (cone) | Yes (Vehicle) | Yes (Vehicle) | Yes |
| **LD2420** | 24GHz FMCW | **3.3V** | **~50 mA** | UART + GPIO | 8 m | $\pm60^\circ$ / $\pm60^\circ$ | Yes | No | No |
| **LD2412** | 24GHz FMCW | 3.3V or 5V | ~90 mA | UART + GPIO | 9 m | $\pm75^\circ$ / $\pm75^\circ$ | Yes | No | Yes |
| **LD2402** | 24GHz FMCW | **3.3V** | **~50 mA** | UART + GPIO | 10 m | $\pm60^\circ$ / $\pm60^\circ$ | Yes | No | No |
| **LD2411** | 24GHz FMCW | 5V | **~50 mA** | UART + GPIO | 6 m (presence)<br>1 m (gesture) | $\pm20^\circ$ / $\pm40^\circ$ | Yes | No (Gestures) | Yes (S variant) |
| **LD116** | 24GHz Doppler | 5V | ~55 mA | **GPIO Only** | 6 m | $\pm41^\circ$ / $\pm38^\circ$ | No (Motion) | No | No |
| **LD1030** | 10.525GHz Doppler | 3.3V - 12V | **~16 mA** | **GPIO Only** | 2 - 8 m | ~110° | No (Micro-motion) | No | No |
| **LD1020** | 10.525GHz Doppler | 3.3V - 12V | **~16 mA** | **GPIO Only** | 2 - 8 m | ~110° | No (Micro-motion) | No | No |
| **LD1010** | 10.525GHz Doppler | 3.0V - 5.0V | **~16 mA** | **GPIO Only** | 2 - 8 m | ~110° | No (Micro-motion) | No | No |
| **RD-01** | 24GHz FMCW | 3.3V | $>100\text{ mA}$ (avg) | UART + GPIO | 5 m | $\pm60^\circ$ / $\pm60^\circ$ | Yes | No | Yes |
| **RD-03D** | 24GHz FMCW 1T2R | 5V | ~92 mA | **UART Only** | 8 m | $\pm60^\circ$ / $\pm30^\circ$ | No (Motion) | **Yes (Motion)** | No |
| **RD-03E** | 24GHz FMCW | 5V | ~80 mA | UART + GPIO | 6 m | $\pm60^\circ$ / $\pm60^\circ$ | Yes | No (Gestures) | No |
| **RD-04** | 10.525GHz Doppler | **3.3V** | **~0.11 mA** | **I2C or GPIO** | 6.5 m | $\pm60^\circ$ / $\pm60^\circ$ | No (Micro-motion) | No | No |
| **XM125** | 60GHz PCR | **1.8V - 3.3V** | **<1 mA - 75 mA** | **SPI, I2C, UART** | **20 m** | $\pm32.5^\circ$ / $\pm26.5^\circ$ | Yes | Yes (Distance) | No |
| **A121 (XE121)** | 60GHz PCR | **1.8V (3.3V IO)** | **<1 uA - 75 mA** | **SPI Only** | **20 m** | $\pm32.5^\circ$ / $\pm26.5^\circ$ | Yes | Yes (Host-based) | No |
| **R24 (Seeed)** | 24GHz FMCW | 5V | ~110 mA | UART + GPIO | 6 - 8 m | $\pm60^\circ$ / $\pm60^\circ$ | Yes | No | No |
| **R60A (Seeed)** | 60GHz FMCW | 5V | ~95 mA | UART + GPIO | 6 m | $\pm50^\circ$ / $\pm50^\circ$ | Yes | Yes (Posture/Falls) | No |
| **C4001** | 24GHz FMCW | 3.3V - 5V | **<=100 mA** | UART + I2C | 16 m (presence)<br>25 m (motion) | 100° / 40° | Yes | Yes (Dist/Speed) | No |
| **C4002** | 24GHz FMCW | 3.6V - 5.5V | **<=100 mA** | UART + GPIO | 10 - 11 m | 120° / 120° | Yes | No | No |
| **C1001 (SEN0623)** | 60GHz FMCW | 5V | **<=100 mA** | UART + GPIO | 11 m | 100° / 100° | Yes | Yes (Posture/Falls) | No |
| **LD6002** | 60GHz FMCW | 5V (4.5V-5.5V) | 100 - 200 mA | UART Only | 6 m | 120° / 120° | Yes | Yes (Heart/Breath) | No |
| **LD1125** | 24GHz FMCW | 3.3V - 5V | ~80 mA | UART Only | 8 m | $\pm22^\circ$ / $\pm24^\circ$ | Yes | No | No |
| **IWRL6432** | 60GHz FMCW | **1.8V - 3.3V** | **0.35 mA - 100 mA** | **SPI, UART, I2C** | 15 m | 120° / 80° | Yes | Yes (Multi-target) | No |

---

## 5. Integration Architecture

### 5.1 ESP32-S3 Pin Reallocation & Wiring (Max 2 GPIOs)

Since we have a maximum of 2 GPIO pins to spare, we must utilize **D0 (GPIO 1)** and **D1 (GPIO 2)**. This requires treating the analog potentiometers (used for manual frequency/volume control) as optional, non-populated components in nodes equipped with radar sensors.

#### Option A: High-Precision Tracking / UART Configuration (2-Pin Interface)
To extract coordinates (LD2450) or adjust sensitivity gates dynamically (LD2410/LD2420), we map the ESP32-S3's hardware serial `UART1` to D0 and D1.

```
       XIAO ESP32-S3 Edge Header                    Radar Module
    +-----------------------------+             +-----------------+
    |               (GPIO 1)   D0 |-----------> | RXD             |
    |               (GPIO 2)   D1 |<----------- | TXD             |
    |                         3V3 |-----------> | VCC (3.3V Mod)  |  (e.g., LD2420 / LD2402)
    |                          5V |-----------> | VCC (5.0V Mod)  |  (e.g., LD2410 / LD2450)
    |                         GND |-----------> | GND             |
    +-----------------------------+             +-----------------+
```
*Arduino Initialization*:
```cpp
#define RADAR_RX_PIN 2 // D1 on XIAO
#define RADAR_TX_PIN 1 // D0 on XIAO
HardwareSerial RadarSerial(1);

void setupRadar() {
    // Note: LD2450/LD2410 default to 256000 bps. LD2412/LD2420/LD2402 default to 115200 bps.
    RadarSerial.begin(256000, SERIAL_8N1, RADAR_RX_PIN, RADAR_TX_PIN); 
}
```

#### Option B: Low-Power Presence Trigger (1-Pin Interface)
If we only need a binary "someone is near" trigger, we can connect the radar's `OUT` pin to **D1 (GPIO 2)** as an external interrupt. This leaves **D0 (GPIO 1)** available for a single analog potentiometer or debugging.

```
       XIAO ESP32-S3 Edge Header                    Radar Module
    +-----------------------------+             +-----------------+
    |               (GPIO 2)   D1 |<----------- | OUT             |
    |                         3V3 |-----------> | VCC (3.3V Mod)  |
    |                         GND |-----------> | GND             |
    +-----------------------------+             +-----------------+
```

---

### 5.2 Battery Power Management & Load Gating

Continuous radar operation will exhaust our battery pack. At 5V and 90mA (450mW), the radar will consume 10.8 Wh per day. On a 30 Wh battery pack, this limits standby runtime to under 3 days.

To resolve this, we will implement **Hardware Power Gating**. By placing a P-channel MOSFET (such as a **DMG2305** or **AO3401**) on the radar module's power rail, the ESP32-S3 can completely shut down power to the radar module during sleep periods.

#### Load Switch Circuit (PMOS Gating)
```mermaid
graph LR
    GPIO[ESP32 D0/D1 Pin] -->|Controls Gate| Res1[10k Pull-up to VCC]
    Res1 --> PMOS[P-Channel MOSFET Gate]
    Source[Power Source 3.3V or 5V] -->|Connected to| PMOS_Source[PMOS Source]
    PMOS_Drain[PMOS Drain] -->|Switched VCC| Radar_VCC[Radar VCC Pin]
    GND[System GND] --- Radar_GND[Radar GND Pin]
```

* **Logic LOW on Control Pin**: PMOS conducts, powering the radar module.
* **Logic HIGH / High-Impedance on Control Pin**: PMOS blocks, cutting current to $< 1\mu\text{A}$.
* **Software Duty Cycling Plan**: 
  When the node is in low-power standby:
  1. The ESP32-S3 wakes from deep sleep via timer (e.g., every 5 seconds).
  2. Sets Control GPIO to LOW, powering the radar module.
  3. Waits 200ms–500ms for the radar module to boot and stabilize.
  4. Polls the presence status.
  5. If presence is detected, the ESP32-S3 enters active state, unmutes the audio amplifier, plays interactive soundscapes, and keeps the radar powered.
  6. If no presence is detected, the ESP32-S3 turns off the radar (Control GPIO HIGH) and re-enters deep sleep.
  7. **Result**: Average standby current of the radar drops from 90mA to **~9mA**, extending battery life by 10x.

---

### 5.3 Interactive Audio & DSP Mapping

The spatial tracking coordinates ($X$, $Y$) and speed ($v$) returned by modules like the **HLK-LD2450** will be mapped to the audio playback pipeline in `src/audio_utils.cpp` and `src/audio_output.cpp`.

```
                    +------------------------------------+
                    |  HLK-LD2450 2D Tracking Radar      |
                    +-----------------+------------------+
                                      |
                                  UART (X, Y, v)
                                      v
                    +-----------------+------------------+
                    |  XIAO ESP32-S3 Core Processing     |
                    +-----------------+------------------+
                                      |
         +----------------------------+----------------------------+
         | (Y-coordinate: Distance)   | (X-coordinate: Angle)      | (Speed: v)
         v                            v                            v
+------------------+         +------------------+         +------------------+
| Volume Gain      |         | Stereo Panning   |         | DSP Modulations  |
| * Closer -> Louder|         | * Left-Right      |         | * Speed -> Pitch |
| * Farther-> Fades|         |   Positioning    |         |   or Tempo change|
+------------------+         +------------------+         +------------------+
```

1. **Volume Gain (Distance - Y-Coordinate)**:
   * Map distance $Y \in [0.5\text{m}, 5.0\text{m}]$ to volume gain $G \in [0.1, 1.0]$.
   * As the target approaches, volume increases smoothly. If the target leaves the sensing zone, the audio gently fades out.
2. **Stereo Panning (Azimuth - X-Coordinate)**:
   * Map the lateral position $X \in [-3.0\text{m}, +3.0\text{m}]$ to stereo pan parameter $P \in [-1.0 \text{ (Full Left)}, +1.0 \text{ (Full Right)}]$.
   * As a person walks across the node, the sound moves across the stereo speakers.
3. **Soundscape Complexity (Target Count)**:
   * **0 Targets**: Muted or soft background ambience (e.g. distant wind).
   * **1 Target**: Solo bird chirp / rustling leaves.
   * **2+ Targets**: Full forest chorus.
4. **DSP Filter Sweep (Speed - $v$)**:
   * Map velocity $v$ to a digital low-pass filter's cutoff frequency.
   * High movement speeds open the filter (making the sound bright and energetic); static or slow movement sweeps the cutoff down (making the sound warm, muffled, and mysterious).

---

## 6. Recommendations

### Recommendation A: The Advanced Interactive Choice (Highly Recommended)
* **Sensor**: **HLK-LD2450**
* **Reason**: This is the only module that provides true **2D target tracking (X/Y coordinates, speed, direction)** for up to 3 people. It makes complex interactive soundscapes possible (e.g. panning sound as a person walks by, changing sound character based on speed).
* **Power Strategy**: Must use **load-gate PMOS switching** to completely turn off the module when the node goes into sleep mode to conserve battery.
* **Interface**: 2-pin UART (RX/TX mapped to D0/D1).

### Recommendation B: The Simple, Low-Power Choice
* **Sensor**: **HLK-LD2420**
* **Reason**: Operates directly at **3.3V** and draws **~50mA** average (the lowest of the FMCW modules). It detects both moving and static presence. Low profile SMD packaging allows for tight integrations.
* **Power Strategy**: Can still benefit from power-gating, but can also run directly from the 3.3V rail if duty-cycled.
* **Interface**: 1-pin GPIO interrupt (OUT pin connected to D1) for simple wake-up and presence triggering. UART pins can be temporarily connected or omitted if configured via Bluetooth (Note: LD2420 does not have BLE, but the LD2412/LD2410C do).
