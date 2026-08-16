# Technical Analysis and Best Practices: TSSOP-28 Mono Amplifier Module (TPA3110D2 / TPA3112D1)

> [!IMPORTANT]
> **Chip package correction:** Although the module is advertised as a TPA3118 (which only exists in a 32-pin package), visual inspection of the PCBA reveals a **28-pin TSSOP package (2x14 pins)**. This confirms the chip is rather a **TPA3110D2** or **TPA3112D1**. Both chips have identical pinout when operated in mono BTL-mode.

## 0. Chip identification
No labels on chip. It looks like a 28-pin HSSOP.
The announced TPA3118 exist only as HSSOP 32-pin.
* TPA-chips with 28 pins:
  * TPA3110/-30/-18/-16: 15 W, 8-26 V, Filter-Free Stereo
  * TPA3111 D1: 10 W mono, 8-26 V supply
  * TPA3112 D1: 25 W mono, 8-26 V supply
  * TPA3113: 6 W stereo, 12 W mono, 8-26 V (deprecated?)
  * TPA3137 D2: 6 W stereo, 12 W mono, 4.5-14.4 V
  * TPA3138 D2: 10 W, 3.5-14.4 V, Stereo
* Clue: Has thermal pad!
  * TPA3110: -30, -18, -16: Yes
  * TPA3111: Nope
  * TPA3112: Yes
  * TPA3113: N/A
  * TPA3137: Yes
  * TPA3138: Yes
* Datasheet pinout matches PCBA layout:
  * TPA3110: Yes
  * TPA3112: Yes    
  * TPA3137: Nope
  * TPA3138: Probably not. Too low voltage range.

Texas Instruments designed the TSSOP-28 package of the mono **TPA3112D1** and the stereo **TPA3110D2** to be pin-compatible for mono BTL operation. This allows board manufacturers to use the **exact same PCB layout** for both chips.

### Side-by-Side Pinout Comparison (TSSOP-28)

| Pin # | TPA3110D2 (Stereo in PBTL) | TPA3112D1 (Native Mono BTL) | PCB Connection / Function |
| :--- | :--- | :--- | :--- |
| **1** | `SD` (Shutdown, Active Low) | `SD` (Shutdown, Active Low) | Connected to external **MUTE/SD** control header. |
| **2** | `FAULT` (Fault output) | `FAULT` (Fault output) | System fault indication. |
| **3** | `LINP` (Left positive input) | `GND` (Ground) | **Grounded** on PCB. |
| **4** | `LINN` (Left negative input) | `GND` (Ground) | **Grounded** on PCB. |
| **5** | `GAIN0` (Gain select LSB) | `GAIN0` (Gain select LSB) | Sets board gain. |
| **6** | `GAIN1` (Gain select MSB) | `GAIN1` (Gain select MSB) | Sets board gain. |
| **7** | `AVCC` (Analog supply power) | `AVCC` (Analog supply power) | Connected to supply rail (PVCC/AVCC). |
| **8** | `AGND` (Analog signal ground) | `AGND` (Analog signal ground) | Signal reference / connected to thermal pad. |
| **9** | `GVDD` (Gate drive LDO supply) | `GVDD` (Gate drive LDO supply) | Internal $7\text{ V}$ LDO output. Decoupled on PCB. |
| **10** | `PLIMIT` (Power limit level) | `PLIMIT` (Power limit level) | Controls maximum output power. |
| **11** | `RINN` (Right negative input) | `INN` (Negative audio input) | Grounded on PCB via AC-coupling capacitor. |
| **12** | `RINP` (Right positive input) | `INP` (Positive audio input) | Connected to board's `IN` pin via AC-coupling capacitor. |
| **13** | `NC` (Not connected) | `NC` (Not connected) | Not connected. |
| **14** | `PBTL` (PBTL Mode Select) | `AVCC` (Analog supply power) | **Connected to AVCC** (HIGH).<br>*(Configures TPA3110D2 to PBTL mono mode; supplies AVCC power to TPA3112D1)*. |
| **15, 16**| `PVCCR` (Power supply right) | `PVCC` (Power supply H-bridge) | Connected to main DC supply ($8\text{ V} - 24\text{ V}$). |
| **17, 21**| `BSPR` / `BSNR` (Bootstrap right) | `BSP` / `BSP` (Bootstrap positive) | Bootstrap capacitors for high-side gate drives. |
| **18, 20**| `OUTPR` / `OUTNR` (Outputs right)| `OUTP` / `OUTP` (Outputs positive) | Tied together to form the **positive output terminal (OUT+)**. |
| **22, 26**| `BSNL` / `BSPL` (Bootstrap left) | `BSN` / `BSN` (Bootstrap negative) | Bootstrap capacitors for low-side gate drives. |
| **23, 25**| `OUTNL` / `OUTPL` (Outputs left) | `OUTN` / `OUTN` (Outputs negative) | Tied together to form the **negative output terminal (OUT-)**. |
| **19, 24**| `PGND` (Power ground) | `PGND` (Power ground) | Tied to main power ground. |
| **27, 28**| `PVCCL` (Power supply left) | `PVCC` (Power supply H-bridge) | Connected to main DC supply ($8\text{ V} - 24\text{ V}$). |

---

## 1. Key Performance Specifications
*   **Supply Voltage Range:** $8\text{ V}$ to $24\text{ V}$ DC (absolute maximum $26\text{ V}$ for TPA3110D2 and TPA3112D1).
*   **Output Power Capability:**
    *   **TPA3110D2 (PBTL Mono):** Rated up to $30\text{ W}$ into $4\text{ }\Omega$ at $16\text{ V}$.
    *   **TPA3112D1 (Native Mono):** Rated up to $25\text{ W}$ into $8\text{ }\Omega$ at $24\text{ V}$.
    *   **With 12.1V Battery Supply (this project):**
        *   Into a $4\text{ }\Omega$ speaker (e.g., Visaton FR 8 WP): **$\approx 15\text{ W}$ continuous RMS power** (at $<1\%$ THD+N).
        *   **Note:** Because output power at $12.1\text{ V}$ is limited by the power supply rail (PVCC) and load resistance ($R_L = 4\text{ }\Omega$), both chips yield virtually identical volume and power limits in this application.

---

## 2. PCBA connectors and external connections
* PCBA inputs:
  * MUTE: Measured ca 140 kOhm pull-down.
  * INPUT+: inf Ohm (to GND). 0.31 nF to GND.

### A. MUTE Header Pin Routing: SD (shutdown/mute)
*   **The Datasheet Pin Definitions:**
    *   **SD (Shutdown, Pin 1):** Active-low logic input (LOW = Shutdown/Hi-Z outputs, HIGH = normal operation). This turns off the LDO, bias generators, and gate drives, reducing quiescent current to $<50\mu\text{A}$. Turn-on delay is **14 ms**.
    *   On the HSSOP-28 package, there is no dedicated MUTE pin. Muting is handled entirely by driving the **SD (Shutdown, Pin 1)** pin low.
*   **The PCBA Implementation:**
    *   The 2-pin header on the PCBA is routed through 1 kOhm resistor (R26) to **SD (Shutdown, Pin 1)**. The SD pin is also connected to a 100 kOhm pull-up (R23) to PVCC (12 V), along with a parallel capacitor (C30) to GND.
    *   **Logic Verification:** In our software, driving `AMP_SD_PIN` HIGH (or not connected) enables playback and driving it LOW shuts the amplifier down into low-power sleep. 

---

### B. Input Coupling and Differential Capability
*   **The Routing & PCBA Implementation:**
    *   One input pin (`RINN` on TPA3110D2 / `INN` on TPA3112D1) is grounded via a capacitor C21 (to GND) to act as the 0 V reference.
    *   The other input pin (`RINP` on TPA3110D2 / `INP` on TPA3112D1) is connected to the board's `IN` pin via a series AC-coupling capacitor C41.
    *   **Measurement:** The `INPUT+: inf Ohm` measurement confirms the presence of the series DC-blocking capacitor. The `0.31 nF` capacitance represents the input RC filter layout to GND.
    *   **Conclusion:** The differential input capability is bypassed on this board to accommodate a single-ended audio line. It operates in a **single-ended input configuration**.
*   **DAC Compatibility:**
    *   The PCM5102A DAC outputs a ground-centered (bipolar) single-ended signal (`L-OUT`/`R-OUT`) ranging from $-3\text{ V}$ to $+3\text{ V}$ relative to `AGND`.
    *   The TPA input pins are biased internally at a $3\text{ V}$ DC offset.
    *   The PCBA includes an AC-coupling capacitor between the external `IN` header pin and the TPA chip's input pin.
    *   **Conclusion:** They are 100% compatible. The capacitor blocks the $3\text{ V}$ DC bias from flowing back to the DAC, while allowing the AC audio waveform to pass cleanly. The 30 kΩ - 60 kΩ input impedance presents a very light load for the DAC, keeping THD at a minimum.

---

### C. GAIN Setting and Input Impedance
*   **The GAIN Settings (TPA3110D2 & TPA3112D1):**
    *   The gain is set by the logic states of **GAIN0 (Pin 5)** and **GAIN1 (Pin 6)**.
    
    | GAIN1 (Pin 6) | GAIN0 (Pin 5) | Amplifier Gain (dB) | Input Impedance ($Z_I$, kΩ) |
    | :--- | :--- | :--- | :--- |
    | 0 (GND) | 0 (GND) | 20 dB | 60 kΩ |
    | 0 (GND) | 1 (HIGH) | 26 dB | 30 kΩ |
    | 1 (HIGH) | 0 (GND) | 32 dB | 15 kΩ |
    | **1 (HIGH)** | **1 (HIGH)** | **36 dB** | **9 kΩ** |

*   **The original PCBA Implementation:**
    *   Pin 5 is pulled low by a 100 kOhm resistor (R28) --> GAIN0 = LOW
    *   Pin 6 is pulled low by a 10 kOhm resistor (R22), and pulled to GVDD (ca 7 V) by 10 kOhm resistor (R27). --> GAIN1 = High
    *   Resulting gain settings: 32 dB (x40 voltage gain).
    *   The corresponding input impedance is **15 kΩ**.

*  **Recommended PCB change:** 
    *   To lower the noise floor, and increase the dynamic range, REMOVE resistor R27
    *   This will set GAIN1 to 0 (LOW), which results in 20 dB gain (x10 voltage gain) and 60 kΩ input impedance. 
    * At 13 V power amp supply and BTL mode, the maximum rms output voltage is about 8.5 V.
    * The DAC is rated for 2.1 V rms output voltage. 
    * --> Still enough voltage headroom to reach full audio loudness
    
  


---

### E. Status LED Power Consumption
*   **The Issue:**
    *   The red status LED on the PCBA is connected directly across the supply input (PVCC) and Ground in series with a resistor (usually 10 kΩ).
    *   This LED remains lit as long as the 12.1V battery rail is connected to the board, even when the chip is in shutdown mode via SD.
    *   **Current Draw:** At $12.1\text{ V}$, a 10 kΩ resistor draws approximately **$1\text{ mA}$** constantly. Over weeks of standby sleeping, this quiescent current will drain the battery unnecessarily.
*   **The Recommendations:**
    Physical Removal: Desolder the LED, or scratch/cut the copper trace leading to it.


---

## 3. Recommended Wiring & Power Sequencing Diagram

```
    [ESP32-S3]                         [PCM5102A DAC]
   GPIO 3 (AMP_SD) ──────────────────> MUTE Header Pin 1 (SD)
                                       MUTE Header Pin 2 (GND)
   
   Analog Output L-OUT ──────────────> IN Header Pin
   Analog GND (AGND)  ───────────────> GND Header Pin
```

### Power-Up Sequence for Pop-Free Audio:
1.  Ensure `AMP_SD_PIN` (GPIO 3) is driven **LOW** (forces TPA shutdown).
2.  Enable the 5 V DC-DC converter to power the DAC.
3.  Start I2S clocks and stream digital silence (zeros).
4.  Wait 50 ms for the DAC PLL and charge pump to stabilize.
5.  Drive `AMP_SD_PIN` **HIGH** to un-mute the TPA.
6.  Wait 15 ms (the turn-on delay $t_{\text{ON}}$).
7.  Begin playing the audio stream.

---

## 4. Pop-Noise Analysis and Mitigation

When unmuting the TPA311x power amplifier by releasing or driving the SD pin, a noticeable "pop" noise can occur. The following analysis outlines the root causes and mitigation strategies for single-ended audio inputs driven by a ground-centered DAC (like the PCM5102A).

### A. Root Causes of Pop Noise

1. **Input DC Bias Mismatch (Missing or Mismatched AC-Coupling)**
   * The TPA inputs are internally biased to a common-mode DC level of approximately $3\text{ V}$.
   * If the negative input (`INN`) is tied to ground with only a resistor and no capacitor, current flows out of the internal bias generator, pulling the DC voltage of `INN` down. 
   * This creates a large, permanent differential DC offset between `INP` ($3\text{ V}$) and `INN` ($<3\text{ V}$). When the amplifier is enabled via SD, this offset is amplified by the Class-D stage, causing a massive voltage step (pop) at the speaker.

2. **Transient Charging Rate Mismatch**
   * During the $10\text{ ms} - 14\text{ ms}$ turn-on phase, the internal bias generators ramp the input pins up to their $3\text{ V}$ common-mode level.
   * If the input path impedances are mismatched (e.g., `INP` is connected to the DAC output which has some resistance, while `INN` is connected directly to ground through its capacitor), they charge at different rates:
     * $\tau_P = (R_{\text{fast-charge}} + R_{\text{source}}) \times C$
     * $\tau_N = (R_{\text{fast-charge}} + 0\text{ }\Omega) \times C$
   * This charging rate difference creates a transient differential voltage during the startup window that is amplified and heard as a pop.

3. **Incomplete Pre-Charging**
   * TI recommends keeping the external input RC time constant below $1\text{ ms}$ to allow the input capacitors to fully charge during the TPA's startup window. 
   * If the coupling capacitors are too large (e.g. $2.2\text{ }\mu\text{F}$ or larger) or source impedance is high, the capacitors do not fully charge in time. Any small component mismatches (such as $5\%$ capacitor tolerance) then cause a significant differential voltage that gets amplified.

4. **SD Pin Dynamics (Switch Bounce / Slow Ramping)**
   * If the SD pin is released mechanically, contact bounce causes the chip to rapidly cycle between active and shutdown states.
   * If the SD pin voltage ramps up too slowly (e.g. via a weak pull-up and a capacitor), the signal spends too much time in the threshold region ($0.8\text{ V} - 2.0\text{ V}$), causing comparator chatter.

### B. Hardware and Software Mitigations

* **Match the AC Impedance on INN:**
  Add a resistor in series with the `INN` capacitor to analog ground. The value of this resistor must **exactly match** the series resistance of the `INP` path (the DAC's output low-pass filter resistor, typically $470\text{ }\Omega$ or $1\text{ k}\Omega$).
  
  $$\text{INP Pin} \longrightarrow \text{Capacitor} \longrightarrow R_{\text{source}} \longrightarrow \text{DAC Output}$$
  $$\text{INN Pin} \longrightarrow \text{Capacitor} \longrightarrow R_{\text{source}} \longrightarrow \text{Analog GND}$$

* **Optimize Coupling Capacitor Values:**
  Use $1\text{ }\mu\text{F}$ or $0.47\text{ }\mu\text{F}$ capacitors. This keeps the time constant low while retaining excellent bass response (cutoff frequency $< 10\text{ Hz}$).

* **Drive the SD Pin Actively:**
  Always drive the SD pin with an active push-pull GPIO from the microcontroller. Do not let it float or use passive pull-ups.

* **Implement Software sequencing:**
  Hold the TPA shutdown (SD LOW) while the DAC powers up, start the I2S clock, output digital silence, wait $50\text{ ms}$ for the DAC charge pump to stabilize, then drive SD HIGH, wait $15\text{ ms}$, and finally start playing audio.

