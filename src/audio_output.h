#ifndef AUDIO_OUTPUT_H
#define AUDIO_OUTPUT_H

#include <Arduino.h>
#include <AudioOutputI2S.h>
#include "config.h"
#include <driver/i2s.h>
#include "time_sync_lora.h"

// External dependencies defined in main.cpp
extern volatile int currentDspMode;

extern volatile int16_t activeDqsDegrees;
extern volatile int16_t activeDfsFreq_mHz;

//extern volatile bool playScheduled;
extern volatile uint32_t scheduledPlayTime;
extern void unmuteAmplifier();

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

    float osc_x = 1.0f;
    float osc_y = 0.0f;
    int16_t last_freq_mHz = -1;
    int16_t last_dqs_deg = -999;
    int last_sampleRate = -1;
    float cos_omega = 1.0f;
    float sin_omega = 0.0f;
    float cos_theta = 1.0f;
    float sin_theta = 0.0f;
    uint32_t norm_counter = 0;

    inline float allpass(float x, float pole, float& x_z1, float& y_z1) {
        float y = pole * (x + y_z1) - x_z1;
        x_z1 = x;
        y_z1 = y;
        return y;
    }

public:
    SpatialAllpassSplitter() {
        osc_x = 1.0f;
        osc_y = 0.0f;
    }

    float process(float monoInput, int sampleRate) {
        // Hilbert Transform Cascades
        float outA0 = allpass(monoInput, a0, xA0, yA0);
        float outA1 = allpass(outA0, a1, xA1, yA1);
        float outReal = allpass(outA1, a2, xA2, yA2);

        float outB0 = allpass(monoInput, b0, xB0, yB0);
        float outB1 = allpass(outB0, b1, xB1, yB1);
        float outImag = allpass(outB1, b2, xB2, yB2);

        int16_t freq_mHz = activeDfsFreq_mHz;
        int16_t dqs_deg = activeDqsDegrees;

        // 1. Update coefficients ONLY if parameters changed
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

        // 2. Update recursive oscillator (complex rotation)
        float next_x = osc_x * cos_omega - osc_y * sin_omega;
        float next_y = osc_y * cos_omega + osc_x * sin_omega;
        osc_x = next_x;
        osc_y = next_y;

        // Normalize periodically to prevent numerical drift
        if (++norm_counter >= 512) {
            norm_counter = 0;
            float len = sqrtf(osc_x * osc_x + osc_y * osc_y);
            if (len > 1e-6f) {
                osc_x /= len;
                osc_y /= len;
            }
        }

        // Combine oscillator phase with static theta offset
        float cos_total = osc_x * cos_theta - osc_y * sin_theta;
        float sin_total = osc_y * cos_theta + osc_x * sin_theta;

        return outReal * cos_total - outImag * sin_total;
    }
};

class FilteredAudioOutputI2S : public AudioOutputI2S {
public:
    FilteredAudioOutputI2S() : AudioOutputI2S(0, EXTERNAL_I2S, 16, APLL_DISABLE) {
        SetLsbJustified(false); // Match FMT -> GND (Philips standard I2S)
        currentSampleRate = 44100; // Fallback default
        volumeGain = VOLUME_DEFAULT; // Default gain
        x0_prev_int = 0;
        y1_prev_int = 0;
        currentBitsPerSample = I2S_BIT_DEPTH;
        
        // Initialize Biquad history states
        bq_x1 = bq_x2 = bq_y1 = bq_y2 = 0.0f;
        i_bq_z1 = i_bq_z2 = 0;
        
        CalculateFilterCoefficients(HIGH_PASS_FREQ);
    }
    
    void SetVolumeGain(float gain) {
        // Set output digital gain as float
        if (gain > VOLUME_LOG_MAX) {
            gain = VOLUME_LOG_MAX;
        }
        if (gain < VOLUME_LOG_MIN) {
            gain = VOLUME_LOG_MIN;
        }
        volumeGain = gain;
    }

    bool WriteSilence_samples(uint32_t numSamples) {
        if (!i2sOn) return false;
        uint8_t bits = currentBitsPerSample;
        for (uint32_t i = 0; i < numSamples; i++) {
            writeI2SSample(0, 0, bits);
        }
        return true;
    }

    bool WriteSilence_ms(uint32_t durationMs) {
        uint32_t frames = (currentSampleRate * durationMs) / 1000;
        return WriteSilence_samples(frames);
    }
    
    void ClearDmaBuffer() {
        if (i2sOn) {
            i2s_zero_dma_buffer((i2s_port_t)portNo);
        }
    }
    
    virtual bool SetRate(int hz) override {
        currentSampleRate = hz;
        
        // Reset filter history to prevent transient noise when sample rate changes
        bq_x1 = bq_x2 = bq_y1 = bq_y2 = 0.0f;
        i_bq_z1 = i_bq_z2 = 0;
        
        CalculateFilterCoefficients(HIGH_PASS_FREQ);
        
        // Let the base class set up standard clock dynamically without re-installing the driver
        bool ret = AudioOutputI2S::SetRate(hz);
        return ret;
    }

    void flush() override {
        yield();
    }
    
    inline int16_t applyGain_int(int16_t sampleVal) {
        // Apply gain on sample(s) using only integer operations (Q15 fixed-point)
        int32_t vol_q15 = (int32_t)(volumeGain * 32768.0f);
        return (int16_t)((sampleVal * vol_q15) >> 15);
    }
    
    inline int16_t applyGain_float(int16_t sampleVal) {
        // Apply gain on sample(s) using floating-point operations (gain value 0.0 - 0.5)
        float val = (float)sampleVal * volumeGain;
        return (int16_t)constrain(roundf(val), -32768, 32767);
    }

    inline void updateWordLength(int bits) {
        // If the bits per sample configuration has changed, re-initialize I2S driver
        int hw_bits = (bits == 16) ? 16 : 32;
        int current_hw_bits = (currentBitsPerSample == 16) ? 16 : 32;
        if (hw_bits != current_hw_bits) {
            reconfigureI2SBits(bits);
        } else {
            currentBitsPerSample = bits; // Just update logically
        }
    }

    inline bool writeI2SSample(int16_t left, int16_t right, int bits) {
        if (!i2sOn) return false;
        size_t written = 0;
        if (bits == 16) {
            // Write standard 16-bit packed stereo sample frame
            uint32_t s32 = (((uint32_t)right & 0xffff) << 16) | ((uint32_t)left & 0xffff);
            i2s_write((i2s_port_t)portNo, &s32, sizeof(uint32_t), &written, portMAX_DELAY);
        } else if (bits == 24) {
            // Write 24-bit resolution inside 32-bit container (lower 8 bits cleared)
            int32_t frame[2];
            frame[0] = (((int32_t)left) << 16) & 0xffffff00;
            frame[1] = (((int32_t)right) << 16) & 0xffffff00;
            i2s_write((i2s_port_t)portNo, frame, sizeof(frame), &written, portMAX_DELAY);
        } else {
            // Write 32-bit stereo sample frame (4 bytes per channel -> 8 bytes total)
            int32_t frame[2];
            frame[0] = ((int32_t)left) << 16;
            frame[1] = ((int32_t)right) << 16;
            i2s_write((i2s_port_t)portNo, frame, sizeof(frame), &written, portMAX_DELAY);
        }
        return written > 0;
    }

    inline float processBiquad(float x0) {
        float y0 = bq_a0 * x0 + bq_a1 * bq_x1 + bq_a2 * bq_x2 - bq_b1 * bq_y1 - bq_b2 * bq_y2;
        bq_x2 = bq_x1;
        bq_x1 = x0;
        bq_y2 = bq_y1;
        bq_y1 = y0;
        if ( fabsf(bq_y1) < 1e-8f ) bq_y1 = 0.0f;
        if ( fabsf(bq_y2) < 1e-8f ) bq_y2 = 0.0f;
        return y0;
    }

    inline float processFirstOrderHP(float x0) {
        float y0 = 0.5f * (1.0f + hp1_alpha) * (x0 - x0_prev) + hp1_alpha * y1_prev;
        x0_prev = x0;
        y1_prev = y0;
        return y0;
    }

    inline int16_t processBiquadInt(int16_t x0_val) {
        int64_t x0_scaled = (int64_t)x0_val << 16;
        int64_t y0_scaled = ((x0_scaled * (int64_t)i_bq_a0) >> 16) + i_bq_z1;
        i_bq_z1 = ((x0_scaled * (int64_t)i_bq_a1) >> 16) + i_bq_z2 - (((int64_t)i_bq_b1 * y0_scaled) >> 16);
        i_bq_z2 = ((x0_scaled * (int64_t)i_bq_a2) >> 16) - (((int64_t)i_bq_b2 * y0_scaled) >> 16);
        return (int16_t)constrain(y0_scaled >> 16, -32768, 32767);
    }

    virtual bool ConsumeSample(int16_t sample[2]) override {
        extern volatile bool stopRequestPending;
        extern volatile int currentDspMode;
        if (stopRequestPending) {
            return false;
        }
        int16_t output_mono = 0;
        float processed_mono = (float)sample[0];
        if (currentDspMode >= 2) {
            // Apply 1st-order high-pass filter (processFirstOrderHP)
            processed_mono = processFirstOrderHP( processed_mono );   
        }
        if (currentDspMode == 3) {
            // Apply mono IIR Hilbert phase rotation and frequency shifting
            processed_mono = spatialSplitter.process(processed_mono, currentSampleRate);
        }
        if (currentDspMode == 4) {
            // Apply stereo IIR Hilbert phase rotation and frequency shifting
            // To be implemented!
            //processed_mono = spatialSplitter.process(sample[0], sample[1], currentSampleRate);
        }
        if (currentDspMode >= 1) {
            // Apply gain
            output_mono = applyGain_float( processed_mono );
        }
        return writeI2SSample(output_mono, output_mono, I2S_BIT_DEPTH);
    }
    
private:
    SpatialAllpassSplitter spatialSplitter;
    int currentSampleRate;
    float alpha_200hz = 0.0f;
    float volumeGain = VOLUME_DEFAULT;
    
    // Previous sample variables (history) for floating-point high-pass
    float x0_prev = 0.0f;
    float y1_prev = 0.0f;
    float hp1_alpha = 0.0f;
    
    // Integer-only high-pass history and coefficient (Q14)
    int32_t alpha_200hz_q14 = 0;
    int32_t x0_prev_int = 0;
    int32_t y1_prev_int = 0;

    // Biquad filter coefficients and history states (Float & Int)
    float bq_a0 = 1.0f, bq_a1 = 0.0f, bq_a2 = 0.0f;
    float bq_b1 = 0.0f, bq_b2 = 0.0f;
    float bq_x1 = 0.0f, bq_x2 = 0.0f;
    float bq_y1 = 0.0f, bq_y2 = 0.0f;

    int32_t i_bq_a0 = 65536, i_bq_a1 = 0, i_bq_a2 = 0;
    int32_t i_bq_b1 = 0, i_bq_b2 = 0;
    int64_t i_bq_z1 = 0, i_bq_z2 = 0;
    
    // Track I2S hardware configurations
    int currentBitsPerSample = 16;
    
    void reconfigureI2SBits(int bits) {
        if (!i2sOn) return;
        
        // 1. Uninstall the existing driver
        i2s_driver_uninstall((i2s_port_t)portNo);
        
        // 2. Set new bits per sample in config (only 16 or 32 at the hardware level)
        i2s_bits_per_sample_t i2s_bps = I2S_BITS_PER_SAMPLE_16BIT;
        if (bits == 24 || bits == 32) {
            i2s_bps = I2S_BITS_PER_SAMPLE_32BIT;
        }
        
        i2s_config_t i2s_config = {
            .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
            .sample_rate = (uint32_t)currentSampleRate,
            .bits_per_sample = i2s_bps,
            .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT,
            .communication_format = (i2s_comm_format_t)I2S_COMM_FORMAT_STAND_I2S,
            .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
            .dma_buf_count = 8, 
            .dma_buf_len = 128,
            .use_apll = APLL_DISABLE,
            .tx_desc_auto_clear = true
        };
        
        // 3. Re-install driver
        i2s_driver_install((i2s_port_t)portNo, &i2s_config, 0, NULL);
        
        // 4. Re-configure pins
        i2s_pin_config_t pin_config = {
            .bck_io_num = I2S_BCLK,
            .ws_io_num = I2S_LRCK,
            .data_out_num = I2S_DOUT,
            .data_in_num = I2S_PIN_NO_CHANGE
        };
        i2s_set_pin((i2s_port_t)portNo, &pin_config);
        
        i2s_zero_dma_buffer((i2s_port_t)portNo);
        
        currentBitsPerSample = bits;
        
        Serial.printf("[I2S] Dynamically reconfigured to %d-bit depth at %d Hz\n", bits, currentSampleRate);
    }

    void CalculateFilterCoefficients(float cutoff_hz = HIGH_PASS_FREQ) {
        float dt = 1.0f / currentSampleRate;
        float RC = 1.0f / (2.0f * PI * cutoff_hz);
        alpha_200hz = RC / (RC + dt);
        alpha_200hz_q14 = (int32_t)roundf(alpha_200hz * 16384.0f);

        // 1st-order High-Pass Filter Coefficient
        float K_1st = tanf(PI * cutoff_hz / (float)currentSampleRate);
        hp1_alpha = (1.0f - K_1st) / (1.0f + K_1st);

        // Biquad Butterworth 2nd-order High-Pass Filter Coefficients
        float Fc = cutoff_hz / (float)currentSampleRate;
        if (Fc >= 0.5f) Fc = 0.49f; // Nyquist limit safety
        float K = tanf(PI * Fc);
        float Q_val = 0.70710678f; // Butterworth
        float norm = 1.0f / (1.0f + K / Q_val + K * K);
        
        bq_a0 = norm;
        bq_a1 = -2.0f * bq_a0;
        bq_a2 = bq_a0;
        bq_b1 = 2.0f * (K * K - 1.0f) * norm;
        bq_b2 = (1.0f - K / Q_val + K * K) * norm;

        // Convert to Q16 integer coefficients
        i_bq_a0 = (int32_t)roundf(bq_a0 * 65536.0f);
        i_bq_a1 = (int32_t)roundf(bq_a1 * 65536.0f);
        i_bq_a2 = (int32_t)roundf(bq_a2 * 65536.0f);
        i_bq_b1 = (int32_t)roundf(bq_b1 * 65536.0f);
        i_bq_b2 = (int32_t)roundf(bq_b2 * 65536.0f);
    }
};

#endif // AUDIO_OUTPUT_H
