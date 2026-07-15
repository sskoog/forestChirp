# Audio DSP and Effects Documentation

This document describes the digital signal processing (DSP) pipeline implemented for the forestChirp nodes to process high-fidelity spatial audio.

---

## 1. Digital High-Pass Filter
To protect the class-D amplifier (TPA3118) and speaker coils from low-frequency saturation, and to remove DC offsets that cause clicks and pops, a digital **1st-order High-Pass Filter (HPF)** is applied to the audio samples before spatial rendering.

### Implementation Details:
* **Cutoff Frequency ($f_c$):** Configured to **150 Hz** (`HIGH_PASS_FREQ`).
* **Design Type:** Bilinear transform first-order high-pass.
* **Math and Coefficients:**
  The digital coefficient $\alpha$ is calculated in `CalculateFilterCoefficients()` using:
  $$K_{1st} = \tan\left(\frac{\pi f_c}{f_s}\right)$$
  $$\alpha = \frac{1 - K_{1st}}{1 + K_{1st}}$$
  
  The sample-by-sample difference equation is computed in `processFirstOrderHP()`:
  $$y[n] = 0.5 \cdot (1 + \alpha) \cdot (x[n] - x[n-1]) + \alpha \cdot y[n-1]$$
  Where $x[n]$ is the input sample, and $y[n]$ is the filtered output sample.

* **Butterworth Option:** The class also supports a 2nd-order Butterworth biquad filter with coefficient calculations mapping fixed-point coefficients in $Q16$ format for optimized execution.

---

## 2. Hilbert Transform & Post-Mixing (DQS and DFS)
Spatial localization and movement are achieved using a wideband **Hilbert Transformer** combined with Single Sideband (SSB) modulation.

```mermaid
graph TD
    MonoInput[Mono Audio Input] --> HPF[High-Pass Filter]
    HPF --> Splitter{Allpass Splitter}
    
    Splitter -->|Path A - Real| AP_A[3-Stage Allpass Filter]
    Splitter -->|Path B - Imag| AP_B[3-Stage Allpass Filter]
    
    AP_A -->|outReal| Mixer[SSB Mixer]
    AP_B -->|outImag| Mixer
    
    DFS[DFS - Frequency Shift] --> PhaseCalc[Phase Accumulator: phi]
    DQS[DQS - Phase Rotation] --> PhaseCalc
    
    PhaseCalc -->|totalPhase: phi + theta| Mixer
    
    Mixer -->|SSB Modulation| Output[I2S Output Sample]
```

### Path Separation (SpatialAllpassSplitter):
The mono input is split into two orthogonal paths (Real and Imaginary) with a constant $90^\circ$ relative phase shift across the audible frequency band. This is implemented via a dual-path allpass filter structure:
* **Real Path (Path A):** 3 cascaded allpass stages with poles at:
  * $a_0 = 0.161758f$
  * $a_1 = 0.733029f$
  * $a_2 = 0.945349f$
* **Imaginary Path (Path B):** 3 cascaded allpass stages with poles at:
  * $b_0 = 0.479401f$
  * $b_1 = 0.876218f$
  * $b_2 = 0.985953f$

### DQS (Dynamic Quadrature Splitter):
Adds a static phase offset ($\theta$) determined by `activeDqsDegrees` (mapped from Potentiometer 1):
$$\theta = \text{activeDqsDegrees} \cdot \frac{\pi}{180}$$

### DFS (Dynamic Frequency Shifter):
Shifts the carrier frequency continuously by incrementing a phase accumulator ($\phi$) at every sample period:
$$\Delta\phi = \frac{2\pi \cdot \text{activeDfsFreq_mHz}}{1000 \cdot f_s}$$
$$\phi[n] = (\phi[n-1] + \Delta\phi) \pmod{2\pi}$$
Where `activeDfsFreq_mHz` represents the frequency shift in millihertz (mapped from Potentiometer 2).

### Post-Mixing (SSB Modulation):
The orthogonal filter outputs (`outReal` and `outImag`) are combined with the accumulated phase `totalPhase = phi + theta` using single-sideband modulation to output a single real value:
$$y[n] = \text{outReal}[n] \cdot \cos(\phi + \theta) - \text{outImag}[n] \cdot \sin(\phi + \theta)$$

---

## 3. Anti-Click / Anti-Pop
Sudden transitions in audio or clock rates can cause loud clicks or pops in class-D amplifiers. The system employs three mechanisms to prevent this:

1. **Mute/Unmute Sequencing:**
   * **Play Start:** The amplifier shutdown line (`AMP_SD_PIN`) is released by setting it to `INPUT` (allowing hardware pull-ups to unmute it). The system inserts a brief delay (`AUDIO_PRE_DELAY_MS`) to allow biasing capacitors and output stages to stabilize before sending audio.
   * **Play End:** When an audio file completes, the system transitions to `PLAYSTATE_AMP_MUTE` and waits for a post-playback gracetime (`AUDIO_POST_GRACETIME_MS` = 25 ms) to let the decoder's buffer drain. It then drives `AMP_SD_PIN` LOW to actively mute the amplifier output stages *before* calling `mp3->stop()`.
2. **Filter History Resets:**
   * When changing audio sample rates (e.g. switching between different audio files), `SetRate()` automatically resets the history registers of all digital filters (`bq_x1 = bq_x2 = bq_y1 = bq_y2 = 0.0f`). This prevents old delay-line samples from creating DC offset spikes.
3. **Overridden Flush:**
   * We overridden `AudioOutputI2S::flush()` to yield to the RTOS scheduler instead of performing a blocking `delay(10)`, eliminating scheduling gaps that trigger clock pops.

---

## 4. DAC Sampling Rates & Clocks
* **Dynamic Sample Rate Switching:** The `SetRate(hz)` function reconfigures the ESP32-S3's internal I2S clock generator on the fly to support files of different sample rates (e.g. 44.1 kHz, 48 kHz).
* **System PLL Clock Routing:** The ESP32-S3 does not support a physical APLL block. Instead, I2S clocks are routed using the System PLL (with APLL disabled) under a static 160 MHz CPU frequency during playback. This generates highly stable clocks, preventing phase noise and pitch drift without driver panics.

---

## 5. DAC Word Length
The PCM5102A DAC is wired in **Philips standard I2S format** (MSB-aligned with a 1-bit delay, FMT pin tied to GND).

* **Depth Compatibility:** The I2S pipeline logical word length is controlled via `I2S_BIT_DEPTH` (configured for 16, 24, or 32 bits).
* **Hardware Word Depth:** At the hardware level, the ESP32-S3 I2S driver is initialized to either:
  * **16-bit mode:** Samples are transmitted as 16-bit values.
  * **32-bit mode:** Used for 24-bit and 32-bit logic.
* **Sample Word Alignment:**
  * **16-bit samples:** Packed directly into the stereo bus.
  * **24-bit samples:** Lifted to the upper 24 bits of a 32-bit container:
    $$\text{frame}[i] = (\text{sample} \ll 16) \ \& \ \text{0xFFFFFF00}$$
  * **32-bit samples:** Stretched to fill the 32-bit container:
    $$\text{frame}[i] = \text{sample} \ll 16$$
