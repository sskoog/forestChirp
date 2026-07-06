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

---

## 0. Chip Identification & Design Symmetry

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

### A. MUTE Header Pin Routing: MUTE vs. SDZ
*   **The Datasheet Pin Definitions:**
    *   **SD (Shutdown, Pin 1):** Active-low logic input (LOW = Shutdown/Hi-Z outputs, HIGH = normal operation). This turns off the LDO, bias generators, and gate drives, reducing quiescent current to $<50\mu\text{A}$. Turn-on delay is **10 ms**.
    *   On the TSSOP-28 package, there is no dedicated MUTE pin. Muting is handled entirely by driving the **SD (Shutdown, Pin 1)** pin low.
*   **The PCBA Implementation:**
    *   The 2-pin header on the PCBA is routed directly to **SD (Shutdown, Pin 1)**.
    *   **Measurement:** The $140\text{ k}\Omega$ pull-down resistor on the MUTE header keeps the chip in shutdown mode when unconnected, preventing turn-on noise.
    *   **Logic Verification:** In our software, driving `AMP_SD_PIN` HIGH enables playback and driving it LOW shuts the amplifier down into low-power sleep. This active-high operational logic confirms it connects to the active-low **SD** pin.

---

### B. Input Coupling and Differential Capability
*   **The Routing:**
    *   One input pin (`RINN` on TPA3110D2 / `INN` on TPA3112D1) is grounded via a capacitor to act as the 0V reference.
    *   The other input pin (`RINP` on TPA3110D2 / `INP` on TPA3112D1) is connected to the board's `IN` pin via a series AC-coupling capacitor.
    *   **Measurement:** The `INPUT+: inf Ohm` measurement confirms the presence of the series DC-blocking capacitor. The `0.31 nF` capacitance represents the input RC filter layout to GND.
    *   **Conclusion:** Yes, the differential input capability is bypassed on this board to accommodate a single-ended audio line. It operates in a **single-ended input configuration**.

---

### C. GAIN Setting and Input Impedance
*   **The GAIN Settings (TPA3110D2 & TPA3112D1):**
    *   The gain is set by the logic states of **GAIN0 (Pin 5)** and **GAIN1 (Pin 6)**.
    
    | GAIN1 (Pin 6) | GAIN0 (Pin 5) | Amplifier Gain (dB) | Input Impedance ($Z_I$, kΩ) |
    | :--- | :--- | :--- | :--- |
    | **0 (GND)** | **0 (GND)** | **20 dB** | **60 kΩ** |
    | **0 (GND)** | **1 (HIGH)** | **26 dB** | **30 kΩ** |
    | 1 (HIGH) | 0 (GND) | 32 dB | 15 kΩ |
    | 1 (HIGH) | 1 (HIGH) | 36 dB | 9 kΩ |

*   **The PCBA Implementation:**
    *   Pin 6 (`GAIN1`) is tied directly to GND on this PCB.
    *   Depending on whether Pin 5 (`GAIN0`) is grounded or pulled high on the layout, the board gain is configured to either **20 dB** ($10\times$ voltage gain) or **26 dB** ($20\times$ voltage gain).
    *   The corresponding input impedance is either **$60\text{ k}\Omega$** or **$30\text{ k}\Omega$**.

---

### D. Compliance with ground-centered DAC Output
*   **The Compatibility:**
    *   The PCM5102A DAC outputs a ground-centered (bipolar) single-ended signal (`L-OUT`/`R-OUT`) ranging from $-3\text{ V}$ to $+3\text{ V}$ relative to `AGND`.
    *   The TPA input pins are biased internally at a $3\text{ V}$ DC offset.
    *   The PCBA includes an AC-coupling capacitor between the external `IN` header pin and the TPA chip's input pin.
    *   **Conclusion:** They are 100% compatible. The capacitor blocks the $3\text{ V}$ DC bias from flowing back to the DAC, while allowing the AC audio waveform to pass cleanly. The $30\text{ k}\Omega - 60\text{ k}\Omega$ input impedance presents a very light load for the DAC, keeping THD at a minimum.

---

### E. Status LED Power Consumption
*   **The Issue:**
    *   The red status LED on the PCBA is connected directly across the supply input (PVCC) and Ground in series with a resistor (usually 10 kΩ).
    *   This LED remains lit as long as the 12.1V battery rail is connected to the board, even when the chip is in shutdown mode via SD.
    *   **Current Draw:** At $12.1\text{ V}$, a 10 kΩ resistor draws approximately **$1\text{ mA}$** constantly. Over weeks of standby sleeping, this quiescent current will drain the battery unnecessarily.
*   **The Recommendations:**
    1.  **Physical Removal:** Desolder the LED, or scratch/cut the copper trace leading to it.
    2.  **High-Side Gating:** If you want to keep the LED, you would need to gate the 12V battery power rail using a P-channel MOSFET controlled by the ESP32 to completely isolate the amplifier board from power during sleep. Desoldering the LED is the simplest and most reliable method.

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
2.  Enable the 5V DC-DC converter to power the DAC.
3.  Start I2S clocks and stream digital silence (zeros).
4.  Wait 50 ms for the DAC PLL and charge pump to stabilize.
5.  Drive `AMP_SD_PIN` **HIGH** to un-mute the TPA.
6.  Wait 10 ms (the turn-on delay $t_{\text{ON}}$).
7.  Begin playing the audio stream.
