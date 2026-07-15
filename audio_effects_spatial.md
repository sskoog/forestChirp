# DSP Architecture Review: ESP32-S3 Spatial Allpass Splitter

This document contains the architectural review and optimized C++ implementation of the `SpatialAllpassSplitter` for the ESP32-S3. The recursive quadrature oscillator (NCO) successfully bypasses expensive trigonometric function calls per sample, and the Single-Sideband (SSB) modulation math for the frequency shift is structurally sound. 

The refactored code below corrects critical logical flaws regarding phase continuity and applies architectural optimizations to fully exploit the Xtensa core.

---

## 1. Corrected Flaw: Phase Discontinuity on Parameter Updates
In the original parameter check block, recalculating the rotation coefficients when the frequency changed was mathematically correct. However, forcibly resetting the oscillator state (`osc_x = 1.0f; osc_y = 0.0f;`) caused an instantaneous snap of the rotating phase vector back to $0^\circ$. This discontinuity manifests as a loud transient click in the audio every time the frequency variable is updated.

**The Fix:** To maintain continuous phase, `osc_x` and `osc_y` are left untouched during a frequency change. The NCO simply adopts the new angular velocity ($\omega$) and continues rotating from its current arbitrary position.

## 2. Corrected Flaw: The Bypass Discontinuity
The original bypass condition (if both DFS and DQS were zero) forced an instantaneous jump from the dynamically rotated state directly to `outReal`. Unless the oscillator coincidentally happened to be at exactly $0^\circ$, this caused a massive waveform discontinuity.

**The Fix:** The bypass block has been removed. If the frequency becomes $0\text{ Hz}$, the angular velocity $\omega$ becomes $0$. The recursive oscillator naturally halts and holds its last known phase position seamlessly.

---

## 3. Allpass Filter Topology Analysis
The implemented allpass difference equation is highly efficient (1 multiply, 2 adds):
`float y = pole * (x + y_z1) - x_z1;`

Taking the Z-transform yields:
$$Y(z) = p \cdot X(z) + p \cdot z^{-1} Y(z) - z^{-1} X(z)$$
$$H(z) = \frac{p - z^{-1}}{1 - p \cdot z^{-1}}$$

While standard Direct Form I allpass filters usually take the form $H(z) = \frac{p + z^{-1}}{1 + p \cdot z^{-1}}$, this topology places the zero at $1/p$ rather than $-1/p$, which shifts the phase response by exactly $180^\circ$ at DC compared to the standard form. Because this identical topology is applied to both the real and imaginary cascades, the relative $90^\circ$ difference between them is perfectly preserved. 

---

## 4. ESP32-S3 Architecture Optimization: Block Processing
The ESP32-S3 features an instruction cache and hardware loop unrolling capabilities. Calling the process function on a per-sample basis incurs massive branching and function-call overhead. Reading global variables inside a per-sample loop forces the compiler to constantly fetch from RAM rather than keeping values in registers.

The class has been refactored to process arrays (blocks) of audio. This allows the compiler to vectorize the math and drastically lowers CPU utilization.

---

## Optimized C++ Implementation

```cpp
#include <math.h>
#include <stdint.h>
#include <stddef.h>

#ifndef PI
#define PI 3.14159265358979323846f
#endif

class SpatialAllpassSplitter {
private:
    const float a0 = 0.161758f;
    const float a1 = 0.733029f;
    const float a2 = 0.945349f;
    const float b0 = 0.479401f;
    const float b1 = 0.876218f;
    const float b2 = 0.985953f;

    float xA0 = 0, yA0 = 0, xA1 = 0, yA1 = 0, xA2 = 0, yA2 = 0;
    float xB0 = 0, yB0 = 0, xB1 = 0, yB1 = 0, xB2 = 0, yB2 = 0;
    
    // NCO State
    float osc_x = 1.0f;
    float osc_y = 0.0f;
    float cos_omega = 1.0f;
    float sin_omega = 0.0f;
    float cos_theta = 1.0f;
    float sin_theta = 0.0f;
    
    // Tracking variables
    int32_t last_freq_mHz = -1;
    int32_t last_dqs_deg = -999;
    int last_sampleRate = -1;
    uint32_t norm_counter = 0;

    inline float allpass(float x, float pole, float& x_z1, float& y_z1) {
        float y = pole * (x + y_z1) - x_z1;
        x_z1 = x;
        y_z1 = y;
        return y;
    }

public:
    SpatialAllpassSplitter() {}

    // Process a block of samples (in-place processing supported if inBuffer == outBuffer)
    void processBlock(const float* inBuffer, float* outBuffer, size_t blockSize, 
                      int sampleRate, int32_t freq_mHz, int32_t dqs_deg) {
        
        // 1. Update Coefficients ONLY if parameters changed (calculated once per block)
        if (freq_mHz != last_freq_mHz || sampleRate != last_sampleRate) {
            float omega = (sampleRate > 0) ? ((2.0f * PI * (float)freq_mHz) / (1000.0f * (float)sampleRate)) : 0.0f;
            cos_omega = cosf(omega);
            sin_omega = sinf(omega);
            last_freq_mHz = freq_mHz;
            last_sampleRate = sampleRate;
        }

        if (dqs_deg != last_dqs_deg) {
            float theta = (float)dqs_deg * PI / 180.0f;
            cos_theta = cosf(theta);
            sin_theta = sinf(theta);
            last_dqs_deg = dqs_deg;
        }

        // 2. High-speed sample loop
        for (size_t i = 0; i < blockSize; i++) {
            float monoInput = inBuffer[i];

            // Hilbert Transform Cascades
            float outA0 = allpass(monoInput, a0, xA0, yA0);
            float outA1 = allpass(outA0, a1, xA1, yA1);
            float outReal = allpass(outA1, a2, xA2, yA2);

            float outB0 = allpass(monoInput, b0, xB0, yB0);
            float outB1 = allpass(outB0, b1, xB1, yB1);
            float outImag = allpass(outB1, b2, xB2, yB2);

            // NCO Rotation (DFS)
            float next_x = osc_x * cos_omega - osc_y * sin_omega;
            float next_y = osc_y * cos_omega + osc_x * sin_omega;
            osc_x = next_x;
            osc_y = next_y;

            // NCO Normalization (Prevent precision drift)
            if (++norm_counter >= 512) {
                norm_counter = 0;
                float len = sqrtf(osc_x * osc_x + osc_y * osc_y);
                if (len > 1e-6f) {
                    osc_x /= len;
                    osc_y /= len;
                }
            }

            // Apply static DQS phase offset
            float cos_total = osc_x * cos_theta - osc_y * sin_theta;
            float sin_total = osc_y * cos_theta + osc_x * sin_theta;

            // Single Sideband Modulation Output
            outBuffer[i] = outReal * cos_total - outImag * sin_total;
        }
    }
};
```