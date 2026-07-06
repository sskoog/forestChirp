# Technical Analysis and Best Practices: TPA3118 PBTL Mono Amplifier Module

This document details the hardware characteristics, pin configurations, schematic analysis, and integration guidelines for the **Shunmaii / Sanwu TPA3118 PBTL Mono 60W Class-D Power Amplifier Module** used in this project.

---

## 1. Key Performance Specifications
*   **Supply Voltage Range:** $8\text{ V}$ to $24\text{ V}$ DC (absolute maximum $26\text{ V}$).
*   **Output Power Capability (Mono PBTL):**
    *   Up to $60\text{ W}$ into $2\text{ }\Omega$ or $4\text{ }\Omega$ loads at $24\text{ V}$ supply (at 10% THD+N).
    *   **With 12.1V Battery Supply (this project):**
        *   Into a $4\text{ }\Omega$ speaker (e.g., Visaton FR 8 WP): **$\approx 15\text{ W}$ continuous RMS power** (at $<1\%$ THD+N).
        *   This is highly efficient ($>90\%$), meaning the board operates completely cool without requiring a heatsink.

---

## 2. Answers to Hardware Questions

### A. MUTE Header Pin Routing: MUTE vs. SDZ
*   **The Datasheet Pin Definitions:**
    *   **SDZ (Shutdown, Pin 2):** Active-low logic input (LOW = Shutdown/Hi-Z outputs, HIGH = normal operation). This turns off the LDO, bias generators, and gate drives, reducing quiescent current to $<50\mu\text{A}$. Turn-on delay is **10 ms**.
    *   **MUTE (Mute, Pin 12):** Active-high logic input (HIGH = Muted outputs, LOW = normal operation). This turns off output switching quickly ($2\mu\text{s}$) but leaves internal reference voltages active, drawing normal quiescent current.
*   **The PCBA Implementation:**
    *   The 2-pin "MUTE" header on the PCBA is routed directly to the **SDZ (Shutdown, Pin 2)** pin of the TPA3118 chip, with a pull-up resistor to the power rail (making it active/on by default when left open).
    *   **Logic Verification:** In our software, driving `AMP_SD_PIN` HIGH enables playback and driving it LOW shuts the amplifier down into low-power sleep. This active-high operational logic confirms it connects to the active-low **SDZ** pin.
    *   **Advantage:** Since it is connected to SDZ, putting the amplifier to sleep during our 60s idle interval reduces the module's standby power to almost zero, conserving battery life.

---

### B. Input Coupling and Differential Capability
*   **The Datasheet PBTL Input Configuration:**
    *   In Parallel Bridge-Tied Load (PBTL) mono mode, the TPA3118 combines the Left and Right channels in parallel to double the output current drive.
    *   The Left inputs (`LINP`, `LINN`) must be **connected directly to Ground**.
    *   The Right inputs (`RINP`, `RINN`) serve as the active differential audio input.
*   **The PCBA Implementation:**
    *   One of the active inputs (typically `RINN`) is connected directly to Ground on the PCB (via a capacitor or trace) to act as the 0V reference.
    *   The other input (`RINP`) is connected to the board's `IN` pin via a DC-blocking (AC-coupling) capacitor.
    *   **Conclusion:** Yes, the differential input capability is bypassed on this board to accommodate a single-ended audio line. It operates in a **single-ended input configuration**.

---

### C. GAIN Setting and Input Impedance
*   **The Datasheet GAIN Settings (Master Mode):**
    *   The voltage at the `GAIN/SLV` pin (Pin 8) sets the digital gain level at boot. Tying Pin 8 to Ground puts the voltage in the $0\text{ V}$ bucket, selecting **20 dB Gain** in Master Mode.
*   **The PCBA Implementation:**
    *   The GAIN pin on this board is tied directly to GND (no resistor divider).
    *   Therefore, the board is configured for **20 dB Gain** ($10\times$ voltage amplification).
    *   **Input Impedance:** In 20 dB gain mode, the chip's input impedance is exactly **$60\text{ k}\Omega$** (tolerance is $\pm 20\%$, meaning it will be at least $48\text{ k}\Omega$).

---

### D. Compliance with ground-centered DAC Output
*   **The Compatibility:**
    *   The PCM5102A DAC outputs a ground-centered (bipolar) single-ended signal (`L-OUT`/`R-OUT`) ranging from $-3\text{ V}$ to $+3\text{ V}$ relative to `AGND`.
    *   The TPA3118 input pins are biased internally at a $3\text{ V}$ DC offset.
    *   The PCBA includes an AC-coupling capacitor (typically $1\mu\text{F}$ to $2.2\mu\text{F}$) between the external `IN` header pin and the TPA chip's input pin.
    *   **Conclusion:** They are 100% compatible. The capacitor blocks the $3\text{ V}$ DC bias from flowing back to the DAC, while allowing the AC audio waveform to pass cleanly from the DAC to the amplifier. The $60\text{ k}\Omega$ input impedance acts as a very light load for the DAC, keeping THD extremely low.

---

### E. Status LED Power Consumption
*   **The Issue:**
    *   The red status LED on the PCBA is connected directly across the supply input (PVCC) and Ground in series with a resistor (usually 10 kΩ).
    *   This LED remains lit as long as the 12.1V battery rail is connected to the board, even when the TPA3118 chip is in shutdown mode via SDZ.
    *   **Current Draw:** At $12.1\text{ V}$, a 10 kΩ resistor draws approximately **$1\text{ mA}$** constantly. Over weeks of standby sleeping, this quiescent current will drain the battery unnecessarily.
*   **The Recommendations:**
    1.  **Physical Removal:** Desolder the LED, or scratch/cut the copper trace leading to it.
    2.  **High-Side Gating:** If you want to keep the LED, you would need to gate the 12V battery power rail using a P-channel MOSFET controlled by the ESP32 to completely isolate the amplifier board from power during sleep. Desoldering the LED is the simplest and most reliable method.

---

## 3. Recommended Wiring & Power Sequencing Diagram

```
    [ESP32-S3]                         [PCM5102A DAC]
   GPIO 3 (AMP_SD) ──────────────────> MUTE Header Pin 1 (SDZ)
                                       MUTE Header Pin 2 (GND)
   
   Analog Output L-OUT ──────────────> IN Header Pin
   Analog GND (AGND)  ───────────────> GND Header Pin
```

### Power-Up Sequence for Pop-Free Audio:
1.  Ensure `AMP_SD_PIN` (GPIO 3) is driven **LOW** (forces TPA shutdown).
2.  Enable the 5V DC-DC converter to power the DAC.
3.  Start I2S clocks and stream digital silence (zeros).
4.  Wait 50 ms for the DAC PLL and charge pump to stabilize.
5.  Drive `AMP_SD_PIN` **HIGH** to un-mute the TPA3118.
6.  Wait 10 ms (the TPA3118 turn-on delay $t_{\text{ON}}$).
7.  Begin playing the audio stream.
