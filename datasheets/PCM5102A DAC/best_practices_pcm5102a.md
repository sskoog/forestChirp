# Best Practices for ESP32 and PCM5102A Integration

This document details the hardware characteristics, configuration jumpers, supported data formats, and click/pop mitigation strategies for the **PCM5102A Stereo DAC** when integrated with the **ESP32 / ESP32-S3** microcontroller, specifically referencing the widely available purple **GY-PCM5102** breakout board.

---

## 1. GY-PCM5102 Breakout Board Overview
The **GY-PCM5102** is a compact, cost-effective Printed Circuit Assembly (PCA) featuring the PCM5102A DAC. It includes:
*   **Onboard 3.3V LDO Regulator:** Allows the board to be powered by **5V (VIN)** or **3.3V** directly.
*   **Charge Pump Circuitry:** Generates a negative voltage rail (**VNEG = -3.3V**) onboard from the positive supply. This enables a ground-centered (bipolar) analog output, eliminating the need for bulky DC-blocking capacitors on `L-OUT` and `R-OUT`.
*   **Analog Low-Pass Filter:** Out-of-band noise is filtered onboard via a passive RC low-pass network before routing to the output jack.
*   **System Clock (SCK) Pull-Down:** The SCK pin need to be pulled to GND to allow for 3-wire I2S interface, regenerating the master clock (MCLK) internally from the I2S Bit Clock (BCLK).
*   **I2S series resitors:** The I2S signals (LCK, DIN, BCK, SCK) are routed through a 22 Ohm series resitor network before the PCM5102A chip. These resitors help to prevent reflections and noise on the I2S signals when driven at high frequencies with sharp edges (fast rise/fall times). 

---

## 2. Hardware Configuration Solder Jumpers
The back of the purple GY-PCM5102 board features four 3-pad solder bridges. By bridging the center pad to the left or right pad, you select the hardware mode of the pins:

```
    [ LOW ]  --- (Center Pad) ---  [ HIGH ]
    (Ground)                        (3.3V VCC)
```

| Jumper | Pin Name | State | Description | Default GY-PCM5102 State |
| :--- | :--- | :--- | :--- | :--- |
| **FLT** | Filter Select | **LOW (GND)**<br>HIGH (3.3V) | **Normal Latency (FIR Filter / Fast Roll-Off)**<br>Low Latency (IIR Filter / Slow Roll-Off) | **LOW** (Normal Latency) |
| **DEMP** | De-Emphasis | **LOW (GND)**<br>HIGH (3.3V) | **De-Emphasis OFF**<br>De-Emphasis ON (Enabled for 44.1 kHz sample rate) | **LOW** (Off) |
| **FMT** | Audio Format | **LOW (GND)**<br>HIGH (3.3V) | **Philips Standard I2S Format**<br>Left-Justified (LJ) Format | **LOW** (I2S) |
| **XSMT** | Soft Mute | LOW (GND)<br>**HIGH (3.3V)** | Soft Mute (Active Low)<br>**Soft Un-Mute (Active / Playing)** | **HIGH** (Un-muted) |

> [!TIP]
> *   **FLT:** FIR (Fast Roll-Off) provides the flattest passband response. Low Latency (Slow Roll-Off) minimizes pre-ringing in the time domain, which is popular in audiophile systems.
> *   **FMT:** Must match your ESP32 software configuration. For standard I2S setups, leave FMT bridged to **LOW** (Philips I2S standard).

---

## 3. Supported Word Lengths and Clocking
The PCM5102A operates using a standard 3-wire or 4-wire serial audio interface.

### A. Supported Formats and Word Lengths
*   **Data Width:** Supports **16-bit, 24-bit, and 32-bit** audio data.
*   **Formats:** Philips I2S and Left-Justified (MSB-first, two's complement).
*   **Clocking Speeds:**
    *   **LRCK (WS):** $8\text{ kHz}$ to $384\text{ kHz}$.
    *   **BCLK:** Must be **32, 48, or 64 times** the LRCK frequency ($32 f_s, 48 f_s, 64 f_s$).
    *   *Note: $16 f_s$ BCLK clocking (16 bit-clocks per stereo frame) is NOT supported by the internal PLL.*

### B. Clock Modes (3-Wire vs. 4-Wire)
1.  **3-Wire Mode (Internal PLL) [SCK -> GND]:**
    *   The SCK pin is tied to Ground (either via the header or the onboard resistor).
    *   The DAC's internal PLL automatically locks onto the incoming BCLK to regenerate the master clock (SCK).
    *   **Jitter Sensitivity:** This mode is sensitive to clock jitter. On microcontrollers without a dedicated Audio PLL (like the ESP32-S3), BCLK is generated using fractional dividers. If BCLK jitter is high, the internal PLL struggles to lock, causing VNEG to sag (e.g., to -2.2V) and producing analog distortion.
2.  **4-Wire Mode (External MCLK) [SCK driven by ESP32]:**
    *   The SCK pin is connected to an external high-precision clock source (e.g., the ESP32's MCLK output).
    *   The internal PLL is bypassed, and the DAC runs directly on the clean external clock.
    *   **MCLK Frequencies:** Must be a standard multiple of the sample rate: $64 f_s, 128 f_s, 192 f_s, 256 f_s, 384 f_s, 512 f_s, 768 f_s, 1024 f_s, 1152 f_s$.

---

## 4. Pop/Click-Free Muting Strategies
Sudden clock changes, digital resets, or power transitions can create large voltage transients (pops and clicks) at the analog output. The PCM5102A provides two layers of hardware protection to achieve pop-free muting.

### A. Zero Data Detect (Auto-Mute)
When the DAC detects continuous **zero-value samples** (digital silence) on both Left and Right channels for **1024 consecutive LRCK cycles** (~23.2 ms at 44.1 kHz), it automatically activates its internal analog mute switches. 
*   This mutes the analog output stage completely, yielding a **120-dB Mute SNR** to silence background noise or hum.
*   The mute is released automatically when non-zero audio data is received.

### B. XSMT Pin (Soft Mute / Soft Un-mute)
The `XSMT` pin (Pin 17) controls the soft mute functionality. 
1.  **Soft Mute (High to Low):**
    *   If `XSMT` is driven from High (3.3V) to Low (0V) in under **20 ns** (e.g., via a GPIO pin), the chip starts a soft digital attenuation ramp.
    *   The volume decreases in **1 dB steps per sample**, taking exactly **104 sample periods** (~2.36 ms at 44.1 kHz) to ramp from 0 dBFS to complete digital silence ($-\infty\text{ dB}$).
    *   Once the ramp finishes, the analog mute switches engage, and the DAC enters low-power standby mode.
2.  **Soft Un-Mute (Low to High):**
    *   When `XSMT` is driven from Low (0V) to High (3.3V) in under **20 ns**, the analog mute switches open, and the volume ramps up in **1 dB steps per sample** over **104 sample periods** back to 0 dBFS.

```
       XSMT High (3.3V) ───┐
                           │ (Rise/Fall time < 20 ns)
       XSMT Low (0V)       └───────────────────────
       
       Audio Level         ███████▒▒░░░   (104-sample ramp down)
```

3.  **External Power-Sense Undervoltage Protection (UVP):**
    *   If `XSMT` is pulled down slowly (over **6 ms or more**) via a capacitor or voltage divider, the chip monitors the voltage level:
        *   At **2.0 V**, the 104-sample soft digital mute starts.
        *   At **1.2 V**, the analog mute switches close immediately, shutting down the DAC core to prevent pops when the power supply collapses.

---

## 5. Implementation
The following configuration is used in this project:
* XSMT = HIGH: Hardware mute disabled (Soft un-mute active).
* FMT  = LOW: Standard I2S (Philips) format.
* SCK  = LOW, assuming 3-wire I2S mode (PLL enabled).
* FLT  = LOW: Normal latency (FIR Filter / Fast Roll-Off).
* DEMP = LOW: De-Emphasis OFF (function not relevant for this application).
* DAC-board supplied with 5.0 V from DC/DC, which is regulated to 3.3 V by on-board linear regulator.

### Software Sequencing Recommendations
Make sure to use the ESP32 internal PLL offering 'nice' fractional clock divider for I2S clock. Relying on the 'hard' fractional clock dividers will generate significant clock jitter, wich will cause audio distortion in the DAC.

```mermaid
sequenceDiagram
    Note over ESP32, DAC: Power-Up Sequence
    ESP32: Prepare 4096 samples of silence (zero-data) in I2S buffer (approx. 100 ms data).
    ESP32->>DAC: Start I2S Clocks (BCLK, LRCK) & Send ZEROS (Silence) on DIN. DAC wakes up on clock, starts PLL and charge-pump. 
    ESP32->>ESP32: Wait 50 ms for DAC to fully stabilize (PLL locks, charge-pump stabilizes).
    ESP32->>AMP: Un-mute power amplifier.
    ESP32: Wait 50 ms to allow amplifier to stabilize.
    ESP32->>DAC: Send Audio Stream (actual data)
    
    Note over ESP32, DAC: Power-Down / Sleep Sequence
    (End of MP3 playback sequence)
    ESP32: Prepare 2048 samples of silence (zero-data) in I2S buffer (approx. 50 ms data).
    ESP32->>DAC: Send ZEROS (Silence) on DIN directly after MP3 stream ends. 1024 The DAC will auto-mute after 1024 silence-samples.
    ESP32->>DAC: Enable AMP mute signal.
    ESP32->>ESP32: Wait 50 ms to allow DAC to complete soft-unmute (if any) and amplifier to stabilize.     
    ESP32->>ESP32: When silence sending completed, stop I2S Clocks (BCLK, LRCK). The DAC will automatically enter low-power sleep mode within a few ms.  
```
