# Technical Analysis and Best Practices: TPA3110D2 (TSSOP-28) Mono Amplifier Module

> [!IMPORTANT]
> **Chip package correction:** Although the module is advertised as a TPA3118 (which only exists in a 32-pin package), visual inspection of the PCBA reveals a **28-pin TSSOP package (2x14 pins)**. This confirms the chip is actually a **TPA3110D2** (or a 28-pin clone equivalent). 
> 
> Below is the corrected analysis based on the Texas Instruments TPA3110D2 TSSOP-28 specifications.

---

## 1. Key Performance Specifications
*   **Supply Voltage Range:** $8\text{ V}$ to $26\text{ V}$ DC (absolute maximum $28\text{ V}$).
*   **Output Power Capability (Mono PBTL):**
    *   Typically rated for **$30\text{ W}$** into $4\text{ }\Omega$ or $8\text{ }\Omega$ loads at $16\text{ V}$ supply.
    *   **With 12.1V Battery Supply (this project):**
        *   Into a $4\text{ }\Omega$ speaker (e.g., Visaton FR 8 WP): **$\approx 15\text{ W}$ continuous RMS power** (at $<1\%$ THD+N).
        *   This is highly efficient ($>90\%$), meaning the board operates completely cool without requiring a heatsink.

---

## 2. Answers to Hardware Questions

### A. MUTE Header Pin Routing: MUTE vs. SDZ
*   **The Datasheet Pin Definitions:**
    *   **SDZ (Shutdown, Pin 2):** Active-low logic input (LOW = Shutdown/Hi-Z outputs, HIGH = normal operation). This turns off the LDO, bias generators, and gate drives, reducing quiescent current to $<50\mu\text{A}$. Turn-on delay is **10 ms**.
    *   **MUTE (Mute, Pin 12):** Active-high logic input (HIGH = Muted outputs, LOW = normal operation). This turns off output switching quickly ($2\mu\text{s}$) but leaves internal reference voltages active.
*   **The PCBA Implementation:**
    *   The 2-pin "MUTE" header on the PCBA is routed directly to the **SDZ (Shutdown, Pin 2)** pin of the TPA3110D2 chip, with a pull-up resistor to the power rail (making it active/on by default when left open).
    *   **MODSEL (Pin 1) & SDZ (Pin 2) Connection:** On your board, `MODSEL` (Pin 1) is tied directly to `SDZ` (Pin 2). 
        *   When `SDZ` is pulled HIGH to wake the chip up, `MODSEL` is pulled HIGH as well, automatically selecting the high-efficiency **SPW modulation mode** at startup.
        *   When `SDZ` is pulled LOW (shutdown), the board goes into ultra-low-current sleep.
    *   **Logic Verification:** In our software, driving `AMP_SD_PIN` HIGH enables playback and driving it LOW shuts the amplifier down into low-power sleep. This active-high operational logic confirms it connects to the active-low **SDZ** pin.

---

### B. Input Coupling and Differential Capability
*   **The Datasheet PBTL Input Configuration:**
    *   In Parallel Bridge-Tied Load (PBTL) mono mode, the TPA3110D2 combines the Left and Right channels in parallel to double the output current drive.
    *   The Left inputs (`LINP`, `LINN` - Pins 10, 11) must be **connected directly to Ground**.
    *   The Right inputs (`RINP`, `RINN` - Pins 4, 5) serve as the active differential audio input.
*   **The PCBA Implementation:**
    *   One of the active inputs (typically `RINN`) is connected directly to Ground on the PCB (via a capacitor or trace) to act as the 0V reference.
    *   The other input (`RINP`) is connected to the board's `IN` pin via a DC-blocking (AC-coupling) capacitor.
    *   **Conclusion:** Yes, the differential input capability is bypassed on this board to accommodate a single-ended audio line. It operates in a **single-ended input configuration**.

---

### C. GAIN Setting and Input Impedance
*   **The Datasheet GAIN Settings (TPA3110D2 TSSOP-28):**
    *   The gain of the TPA3110D2 is set by the state of two pins: **GAIN0 (Pin 7)** and **GAIN1 (Pin 8)**.
    
    | GAIN1 (Pin 8) | GAIN0 (Pin 7) | Amplifier Gain (dB) | Input Impedance ($Z_I$, kΩ) |
    | :--- | :--- | :--- | :--- |
    | **0 (GND)** | **0 (GND)** | **20 dB** | **60 kΩ** |
    | **0 (GND)** | **1 (HIGH)** | **26 dB** | **30 kΩ** |
    | 1 (HIGH) | 0 (GND) | 32 dB | 15 kΩ |
    | 1 (HIGH) | 1 (HIGH) | 36 dB | 9 kΩ |

*   **The PCBA Implementation:**
    *   Pin 8 (`GAIN1`) is tied directly to GND on this PCB.
    *   Depending on whether Pin 7 (`GAIN0`) is grounded or pulled high on the layout:
        *   The board gain is configured to either **20 dB** ($10\times$ voltage gain) or **26 dB** ($20\times$ voltage gain).
        *   The corresponding input impedance is either **$60\text{ k}\Omega$** or **$30\text{ k}\Omega$**.

---

### D. Compliance with ground-centered DAC Output
*   **The Compatibility:**
    *   The PCM5102A DAC outputs a ground-centered (bipolar) single-ended signal (`L-OUT`/`R-OUT`) ranging from $-3\text{ V}$ to $+3\text{ V}$ relative to `AGND`.
    *   The TPA3110D2 input pins are biased internally at a $3\text{ V}$ DC offset.
    *   The PCBA includes an AC-coupling capacitor (typically $1\mu\text{F}$ to $2.2\mu\text{F}$) between the external `IN` header pin and the TPA chip's input pin.
    *   **Conclusion:** They are 100% compatible. The capacitor blocks the $3\text{ V}$ DC bias from flowing back to the DAC, while allowing the AC audio waveform to pass cleanly. The $30\text{ k}\Omega - 60\text{ k}\Omega$ input impedance presents a very light load for the DAC, keeping THD at a minimum.

---

### E. Status LED Power Consumption
*   **The Issue:**
    *   The red status LED on the PCBA is connected directly across the supply input (PVCC) and Ground in series with a resistor (usually 10 kΩ).
    *   This LED remains lit as long as the 12.1V battery rail is connected to the board, even when the TPA3110D2 chip is in shutdown mode via SDZ.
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
5.  Drive `AMP_SD_PIN` **HIGH** to un-mute the TPA3110D2.
6.  Wait 10 ms (the TPA3110D2 turn-on delay $t_{\text{ON}}$).
7.  Begin playing the audio stream.
