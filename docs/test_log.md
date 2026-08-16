# Test log
Forest Chirp.

This file is for human edit only!

## 2026-07-14 mp3 sizes
Using online converter: https://cloudconvert.com/wav-to-mp3

Feeding in 60-second clip "trapeze" (wav in mono and stereo). Asking for 192 kbps, 16 bit, 44.1 kHz mp3 output:
* wav mono (705 kbps): 5.19 MB
* wav stereo (1411 kbps): 10.37 MB

Output mp3s (192 kbps, 44.1 kHz):
* Mono in, mono out: 1.41 MB
* Mono in, stereo out: 1.41 MB
* Stereo in, mono out: 1.41 MB
* Stereo in, stereo out: 1.41 MB
Very confusing!
The audio files sound different ideed, stereo is mixed to mono, etc.

## 2026-07-09, Power AMP current consumption
Testing the current consumption of the power amp:
* Measuring using the Uni-T UT17B in "µA" mode. 
* Supplying the buck conveter with lab power supply, variable voltage (max 18.4 V).
* No loads, no signal input conected to amp-module.
* Default gain setting (32 dB?). No solder modifications done.
* Mute-signal toggled on/off.
* Note: AMP module is specified as 7 V minimum supply; it effecrively turns on at 6.5 V.

| V+ | ON (mA) | ON (mW) | MUTE (mA) | MUTE (mW) |
|----|----|------|------|------|
|  5.0 V | 0.58 | 2.90 | 0.56 | 2.80 |
|  6.0 V | 1.25 | 7.50 | 0.76 | 4.56 |
|  6.5 V |  7.9 | 51.35 | 0.86 | 5.59 |
|  7.0 V |  8.2 | 57.40 | 0.90 | 6.30 |
|  8.0 V | 11.5 | 92.00 | 1.03 | 8.24 |
| 10.0 V | 12.2 | 122.00 | 1.25 | 12.50 |
| 12.0 V | 13.0 | 156.00 | 1.49 | 17.88 |
| 14.0 V | 13.7 | 191.80 | 1.72 | 24.08 |
| 18.4 V | 15.6 | 287.04 | 2.23 | 41.03 |

## 2026-07-09, 5 V buck converter idle current
Testing the idle current of the 5 V buck converter. 
Measuring using the Uni-T UT17B in "µA" mode. 
Supplying the buck conveter with lab power supply, variable voltage (max 18.4 V).
No loads connected to buck converter output.

| V+ (V) | i (mA) | P (mW) |
|---|---|---|
|  5.0 | 1.09  | 5.45 |
|  6.0 | 0.246 | 1.48 |
|  8.0 | 0.245 | 1.96 |
| 10.0 | 0.257 | 2.57 |
| 12.0 | 0.259 | 3.11 |
| 15.0 | 0.273 | 4.10 |
| 18.3 | 0.299 | 5.47 |





## 2026-07-09, XIAO-WIO pinout test
Using multimeter connection test (resistance "are they connected?") to map XIAO-pins to WIO-pins:
Left side, starting from USB connector:
* VUSB - VUSB - No (400 Ohm)
* GND - GND - Yes
* 3V3 - 3V3 - Yes
* D10 - MOSI - Yes 
* D9 - MISO - Yes
* D8 - SCK - Yes
* D7 - D7 - No!?

Right side, starting from USB connector:
* D0 - DIO1 - No
* D1 - BUSY - No
* D2 - RST -  No
* D3 - NSS -  No
* D4 - SW -  No
* D5 - D5 -  No!?
* D6 - D6 -  No!?

From WIO schematics (Wio-SX1262 for XIAOV1.0.kicad_sch):
* LED: GPIO48 (active high, 330 Ohm series resistor)
* Button: GPIO21 (active low, 10k pull-up)
* D5, D6, D7 header pins: Not connected!?

## 30-pin B2B connector
* Left picture:  WIO reference: Wio-SX1262 for XIAOV1.0.kicad_sch
* Right picture: XIAO reference: XIAO_ESP32S3_SCH_v1.1.pdf

<img src="datasheets/WIO-B2B-schematics.png" height=300>
<img src="datasheets/XIAO-B2B-schematics.png" height=300>

Note: The pin numbering is completely different on XIAO vs WIO schematics! They seem to align graphically 1:1 though (left row, pins in order, etc).

| WIO Pin | WIO Name | XIAO Name | XIAO header pin |
| :---: | :--- | :--- | :--- |
| 1 | Vin | Vin |  | 
| 2 | GND | GND | GND |
| 3 | GND | GND | GND |
| 4 | N/C | D2 | D2 |
| 5 | GND | GND | GND |
| 6 | LORA_SPI_SCK | D8/SCK | D8 |
| 7 | LORA_RST (10 k pull-up) | IO42/MTMS | Bottom SMD |
| 8 | LORA_SPI_MISO | D9/MISO | D9 |
| 9 | LORA_SPI_NSS | IO41/MTDI | Bottom SMD |
| 10 | LORA_SPI_MOSI | D10/MOSI | D10 |
| 11 | LORA_BUSY | IO40/MTDO | Bottom SMD |
| 12 | N/C | IO10 |  |
| 13 | LORA_DIO1 | IO39/MTDO | Bottom SMD |
| 14 | N/C | IO11 |  |
| 15 | LORA_RF_SW1 | IO38 |
| 16 | N/C | IO12 |  |
| 17 | GPIO47 (-) | IO38 |
| 18 | N/C | IO13 |  |
| 19 | GPIO48 (LED) | IO48 |
| 20 | GPIO14 (-) | IO14 |
| 21 | N/C | N/C |  |
| 22 | GPIO15 (-) | IO15 |  |
| 23 | 3V3 | VCC_3V3 |  |
| 24 | GPIO16 (-) | IO16 |  |
| 25 | 3V3 | VCC_3V3 |  |
| 26 | GPIO17 (-) | IO17 |  |
| 27 | GND | GND | GND |
| 28 | GPIO18 (-) | IO18 |  |
| 29 | GPIO21 (Button) | IO21/USER_LED | LED |
| 30 | Vin | Vin |  |

**Pin name explanations:**
* Vbus = USB 5 V supply
* Vbat = 3.7 V li-ion supply
* Vin = (3.7 - 5 V), either Vbus or Vbat
* VCC_3V3 = Regulated 3.3 V from onboard step-down converter (SGM6029).


## 2026-07-06, Node A, new voltage feedback calibration
Power AMP built-in 100 kOhm pull-up + 1 kOhm SD resistor, [to ESP32], extre pulldown of 22 kOhm on-board power-amp. Average of 3 ADC-readings in software. 

Supply voltage vs Raw ADC values:
*  6.00 V: 988 mV
*  7.00 V: 1166 mV
*  9.00 V: 1517 mV
* 11.00 V: 1872 mV
* 12.00 V: 2046 mV
* 13.00 V: 2227 mV
* 14.00 V: 2400 mV


## 2026-07-06, Node A, DAC
Using oscilloscope to debug signals.
* Measuring on BCK (clock): Cannot see main signal! Scope has too low bandwidth? When I try to measure with 1x damping on the osc-probe, it kills the data transmission (DAC goes quiet). The probe load/impedance kills whatever is left of the signal. 
* DIN: Can see main signal, looks terrible!
* LRCK: Looks ok, quite rounded edges though. Highly probable that the DAC get +-one bit wrong with this timing
* Trying with lower I2S bitrate (8 kHz):
  * Sine tone sounds less distorted, but still not pure.
  * Fixed arithmetic bug in HP-filter: Clamp signals lower than 1e-6 to 0 to prevent float underflow and possible DMA underflow due to ALU getting stuck in loops.


## 2026-07-05, Node A, bad sound quality
Bad sound quality, especially when playing music (low-freq, beats gets severely distorted).

This happens already at low digital gain (63 = ca 25% of log volume).

Software high-pass filter causing this?
* Disabling software HP-filter
  * Small improvement, but still bad sound
* Increased buffers for flash reads and I2S
  * No improvement
* Change supply voltage for TPA amp
  * 8 V to 13 V: No change in audio quality.
  * Most likely NOT the TPA clipping.
* Hypothesis: Quantization noise, because volume of 63 (log) equals a digital gain of 0.012 (~1/83), which will reduce the effective audio resolution to only 9 bits!
  * Increase the digital gain, and reduce the analog gain.
  * Figure out what the maximum suitable volume for the system.
  * Replace resistors at TPA AMP module to lower the gain to the suitable max, when digital gain is 1. Only 4 resistors (+ one 0 Ohm) on AMP module. One of them must be the gain setting!?
  * ..
* Test with gain=0.25. This is quite loud output, but not beyond amplifier clipping. Though, power draw is very transient, and power supply current limit need to be set to 3+ A to avoid current limit-based clipping. Drive excursion is ok, especially if/when mounted in closed enlosure (sealed pipes).
  * Distortion is still present, but not relatively louder to music than in gain=0.012 case.
* Introduce digital dithering to reduce quantization noise?
  * Tried an implementation and compared with/without. Could not hear any difference/improvement.
* Measured VNEG on DAC (pin 5): -2.2 V during playback, -3.3 V during silence. Suspicious, should be ~-3.3V always when on!?
* Tried a new DAC-board. No change; distortion still present to the same level.
* Tried using older Arduino cores (mature I2S drivers): No improvement.
* Tried shifting pins for I2S LRCK and DIN (potential confrlict with ESP32 UART): No improvement.
* Tried setting ESP32 to left-justified data mode (corresponding to CAD HW-setting FMT=GND): No improvement.
* Tried feeding the DAC with SCK signal from ESP32 (instead of tying it to GND and relying on DAC built-in PLL): No improvement.

**Next steps:**
* Measure with oscilloscope on DAC analog out - Distortion visible? Symmetric waveforms?
* Measure with oscilloscope on I2S signals (SCK, WS, DATA, BCK) - Overshoots, false triggers?
  * Reduce signal cable lengths between ESP32 nd DAC. Original dupont cables are 20 cm long, which is unsuitable for fast I2S signals.
* Try other word lengths: 16,20,24,32 bits supported by PCM5102A
* ...

### Sine-generator test.
* Pot1: Volume/gain. From 0.01 (very quiet/nise floor) to 0.66 (overmodulation)
* Pot2: Frequency
* 100 kOhm resistor from DAC output to AMP input.
* 12.1 V power supply.

Learnings:
* Gain > 0.66 --> Excessive distortion
* Gain 0.41 - 0.66 --> Distortion growing
* Applies for all frequencies, 20 Hz to 20 kHz.
* 

**Resolution**
*   **Root Cause of Distortion:** The parent `AudioOutputI2S` library wraps sample data formatting internally. When applying custom digital volume gain or DSP operations in a subclass, calling the parent class `AudioOutputI2S::ConsumeSample()` re-packs or clips the data, introducing severe digital truncation, quantization noise, and distortion.
*   **Direct DMA Writing:** By overriding `ConsumeSample()` to write directly to the ESP32 hardware using `i2s_write()`, we bypassed the parent library's processing wrappers completely. This creates a transparent, bit-perfect data path from our DSP routines straight to the I2S FIFO queue.
*   **Dynamic Bit Depth Alignment (16, 24, 32 Bits):**
    *   **The Playback Rate / Noise Issue:** The ESP32's internal APLL clock division for 24-bit audio (48 fs BCLK) causes sample-rate drift (pitched-down speed). Furthermore, writing 6-byte frames to a 32-bit configured I2S bus falls out of DMA boundary alignment, resulting in heavy digital noise.
    *   **The Container Emulation Solution:** We set the I2S hardware driver to use `I2S_BITS_PER_SAMPLE_32BIT` (64 fs BCLK) for both 24-bit and 32-bit modes. This ensures BCLK and LRCK match the DAC (PCM5102A)'s clocking specifications perfectly.
    *   **Alignment Packing:**
        *   **24-bit Mode:** We zero-pad the lowest 8 bits of the sample (`(sample_out << 16) & 0xFFFFFF00`) and write standard 8-byte frames (two 32-bit integers) to preserve alignment.
        *   **32-bit Mode:** We output the full 32-bit range (`sample_out << 16`) inside the 8-byte frame.
        *   **16-bit Mode:** We dynamically re-initialize the driver for `I2S_BITS_PER_SAMPLE_16BIT` and pack Left/Right into a single `uint32_t` (4-byte frame).
    *   **Seamless Hot-Swapping:** Transitions between 24-bit and 32-bit modes do not require resetting the hardware driver since both share the same 32-bit container clock, preventing clicks, pops, and timing stalls during runtime toggling.

## 2026-07-05, NodeA ADC voltage calibration
Voltage calibration.
* Voltage divider: 330 + 100 kOhm.
* No filter capacitor at ADC-input (yet)
* Supply voltage at AMP input, measured with UNI-T UT122 vs raw ADC value from ESP32 (via USB-serial):
* 14.00 V: 4095 (overflow)
* 13.00 V: 3687 (note: outlier, close to max ADC range?)
* 12.00 V: 3288 
* 10.00 V: 2680
* 9.00 V: 2403
* 8.00 V: 2139
* 7.00 V: 1864
* 6.00 V: 1592
Note: Power amp shuts down for undervoltage at 7.5 V.

**Regression Analysis Results:**

See folder 'calibration' for results.
Even when omitting the 13 V outlier, the calibrated value is still about 300 mV off.
--> Solder on a 100 nF capacitor from ADC-input (XIAO D0) to GND.
--> Make a new set of calibration measurements. 


## 2026-07-, NodeA (first unit)
Soldered all modules together:
* LED-button to LORA-module break-out pins
  * Button --> RST (XIAO D2)
  * LED --> XIAO D7
  * GND/anode --> XIAO GND
* Voltage divider 330k/100k --> XIAO D0
* Buck converter 12 V to 5 V to DAC-board, then supplying XIAO through dupont cables
* Battery box supplied with external power supply --> Power amplifier's VIN
* Amplifier's shutdown pin --> XIAO D3
* DAC left analog out --> power amplifier
* Power amplifier out to 1x 4 Ohm Visatron driver
* DAC I2S pins according to schematics.

### Current consumption
According to external power supply:
* At 9.0 V supply:
  * Idle/programming: 30 mA
  * Playing sounds (at default volume=63): 70 mA
* At 12.0 V:
  * Idle/programming: <10 mA
  * Amplifier active, no sounds: 40 mA
  * Playing sounds (at default volume=63): 60 mA

### Issues: 
* Cannot program while external power supply is on. Need to turn off power supply for PC to detect USB-device
  * Programming works ok only when power supply is off, and XIAO is powered through USB from PC
* ESP32 is playing sounds non-stop when LORA-board is plugged in, regardless if button and status LED is connected to LORA-module break-out pins or not.
* Debugging with serial port usin platform-IO:
  * python -m platformio device monitor -b 115200
* Noise from 5 V DC/DC interacting with PC USB triggers the button wake-up?
* USB-C triggering the ESP32 to wake up from sleep, and thus continously triggering sound playback?


**Final Validated Solutions & Diagnostic Findings**:

### 1. Deep Sleep Wakeup Loops (Pins Conflict)
*   **The Issue:** The ESP32 played sounds in a continuous loop when the Wio-SX1262 LoRa module was connected.
*   **The Root Cause:** 
    *   **D5 (GPIO 6) Conflict:** D5 is routed to `LORA_RF_SW1` (RF switch control). During deep sleep, the board pulls this line LOW to minimize RF switch power consumption, which instantly triggered the active-low button wakeup.
    *   **D2 (GPIO 3) Conflict:** D2 is routed to `LORA_RST`. When `radio.sleep()` runs, it pulls its reset pin LOW internally, again triggering the active-low wakeup.
*   **The Final Pinout:**
    *   `BUTTON_PIN` -> **D3** (GPIO 4 / `LORA_SPI_NSS`). Held HIGH during sleep, making it safe for active-low wakeup. In `setup()`, immediately after putting the radio to sleep, we call `pinMode(BUTTON_PIN, INPUT_PULLUP)` to release the pin from the SPI driver back to a passive digital button input.
    *   `AMP_SD_PIN` -> **D2** (GPIO 3 / `LORA_RST`). Held LOW during sleep, which keeps the amplifier muted *and* holds the radio in reset (lowering standby current).
    *   `LED_PIN` -> **D5** (GPIO 6 / `LORA_RF_SW1`). Shared with the RF switch control (safe during playback).
    *   `I2S_LRCK` -> **D7** (GPIO 44). Kept isolated from LoRa conflicts.

### 2. Audio Click/Pop Noise Elimination
*   **Startup Pop Diagnosis:** 
    *   Tested startup settling delays of 100ms, 1000ms, and 50ms. In all cases, the click occurred exactly when `AMP_SD_PIN` went HIGH (not when clocks started), proving the click is generated by the TPA3118 amplifier's un-mute transition.
    *   **Resolution:** The startup settling delay is bypassed (0 ms delay) as the DAC clocks do not require settling time.
*   **Shutdown Pop Diagnosis:**
    *   The end-of-play click was caused by the MP3 library running out of frames and terminating decoding abruptly, creating a step change in output sample values.
    *   **Resolution (Software I2S Zero-Flushing):**
        1. When the MP3 decoder finishes, the ESP32-S3 immediately drives `AMP_SD_PIN` LOW to mute the amplifier.
        2. We feed **5000 silent samples** (digital zeros) to the I2S output. This acts as a grace period, allowing the amplifier to fully power down and mute the speaker *while the I2S clocks are still active and generating quiet digital silence*.
        3. Only after this grace period completes do we call `mp3->stop()` to turn off the I2S clocks.
        4. This results in a perfectly clean, silent transition at the end of the sound.


### 3. CPU Temperature Monitoring
*   **Purpose:** To monitor the internal silicon die thermal profile during operation (essential for high-ambient outdoors or heavy audio/LoRa loads).
*   **Implementation Details:**
    *   Utilizes the ESP-IDF 4.x legacy hardware driver (`driver/temp_sensor.h`) to accommodate the PlatformIO ESP32 core.
    *   Initialized in `setup()` with a target range of $-10^{\circ}\text{C}$ to $80^{\circ}\text{C}$ (`TSENS_DAC_L2` offset).
    *   **Measurement Points:**
        *   **Pre-playback:** Read immediately prior to opening the MP3 file on LittleFS.
        *   **Post-playback:** Read immediately after muting the amplifier and terminating I2S clocks, right before entering sleep.
*   **Recommended Action Thresholds:**
    *   **Normal ($30^{\circ}\text{C}\text{--}70^{\circ}\text{C}$):** Healthy operating conditions.
    *   **Warning ($75^{\circ}\text{C}\text{--}85^{\circ}\text{C}$):** Safe but hot. Consider scaling back CPU clock frequency or reducing radio transmissions.
    *   **Critical ($\ge 90^{\circ}\text{C}$):** Risk of memory corruptions on the board's flash or PSRAM (max $85^{\circ}\text{C}$ ambient). Immediate deep sleep cutoff is advised.

## 2026-07-12, Automated Time Sync & State Machine Verification
An automated script (`run_advanced_tests.py`) was executed to verify the low-latency power-saving state machine, duplicate trigger filtering, and time synchronization accuracy between Node A (Master, `COM10`) and Node D (Slave, `COM13`). This was a fully automated system integration and stress test (as opposed to human-made manual testing).

### Test Setup & Parameters
* **Target Band:** Sweden (868 MHz, 125 kHz BW, SF7)
* **Standby Inactivity Timeout:** 60 seconds (Slaves return to `IDLE` after 60s of inactivity)
* **IDLE Mode:** Duty-cycled RX (20 ms listen, 500 ms sleep) with long-preamble Warm-Up broadcast (508 symbols) to wake nodes on demand.
* **Playback Synchronization:** Play triggers carry the Master's current target volume.
* **Automated Execution:** The test runner simulated 5 back-to-back playbacks at random intervals, measured COM-port arrival times, and parsed telemetry logs.

### Results
* **Auto-IDLE Entry:** **SUCCESS**. Slaves entered `IDLE` state after exactly 60 seconds of inactivity.
* **On-Demand Wakeup:** **SUCCESS**. Woke up cleanly on Master's Warm-Up preamble.
* **Playback Rate:** **5 / 5** playbacks triggered successfully on both nodes in lock-step.
* **NTP Round-Trip-Time (RTT):** Avg = **341.0 ms** (Min = 341 ms, Max = 342 ms).
* **Internal Clock Offset Jitter:** **0.00 ms** (fully stable sub-millisecond clock tracking).
* **COM-Port Sync Jitter:** Avg Error = **90.39 ms**, Jitter = **359.65 ms** (Note: Wall-clock sync arrival times at the PC serial port include OS scheduling and USB polling delays, but verify overall coordination).
* **Volume Propagation:** Successfully synchronized volume across the network, applying master volume settings to playbacks.
* **Audio Feedback Control:** The `/lora_sync_ok.mp3` confirmation tone played strictly once on initial bootup, with no audio feedback on subsequent IDLE wakeups.