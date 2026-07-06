#ifndef AUDIO_OUTPUT_H
#define AUDIO_OUTPUT_H

#include <Arduino.h>
#include <AudioOutputI2S.h>
#include "config.h"
#include <driver/i2s.h>

// External dependencies defined in main.cpp
extern volatile int currentDspMode;
void printI2SRegisters();

class FilteredAudioOutputI2S : public AudioOutputI2S {
public:
    FilteredAudioOutputI2S() : AudioOutputI2S(0, EXTERNAL_I2S, 16, APLL_ENABLE) {
        SetLsbJustified(false); // Match FMT -> GND (Philips standard I2S)
        currentSampleRate = 44100; // Fallback default
        volumeGain = 0.1f; // Default gain
        x0_prev_int = 0;
        y1_prev_int = 0;
        currentBitsPerSample = 16;
        
        // Initialize Biquad history states
        bq_x1 = bq_x2 = bq_y1 = bq_y2 = 0.0f;
        i_bq_z1 = i_bq_z2 = 0;
        
        CalculateFilterCoefficients(200.0f);
    }
    
    void SetVolume(uint8_t vol) {
        // Obsoleted by potentiometer SetVolumeGain
    }
    
    void SetVolumeGain(float gain) {
        if (gain > 0.5f) {
            gain = 0.5f;
        }
        if (gain < 0.01f) {
            gain = 0.0f;
        }
        volumeGain = gain;
    }
    
    virtual bool SetRate(int hz) override {
        currentSampleRate = hz;
        
        // Reset filter history to prevent transient noise when sample rate changes
        bq_x1 = bq_x2 = bq_y1 = bq_y2 = 0.0f;
        i_bq_z1 = i_bq_z2 = 0;
        
        CalculateFilterCoefficients(200.0f);
        
        // Let the base class set up standard 16-bit clock first
        bool ret = AudioOutputI2S::SetRate(hz);
        if (!ret) return false;
        
        // If we are currently in 24-bit or 32-bit mode, re-apply the clock setting!
        if (currentBitsPerSample != 16) {
            reconfigureI2SBits(currentBitsPerSample);
        }
        
        #ifdef ESP32
        delay(2);
        // Print registers to verify the standard clean 16-bit config
        printI2SRegisters();
        #endif
        
        return true;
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
        int16_t sample_out[2];
        sample_out[0] = sample[0];
        sample_out[1] = sample[1];

        int bits = 16;  // Default 16 bits
        #if 0
            // Dynamically select the bits per sample based on currentDspMode
            if (currentDspMode == 2) {
                bits = 24;
            } else if (currentDspMode == 3) {
                bits = 32;
            }
            updateWordLength(bits);
        #endif

        const int mix_mode = currentDspMode;
        switch (mix_mode) {
            case 1: {
                // 1. Mono: Scale by 1/8, NO FLOAT OPERATIONS!
                // Baseline
                int16_t val = sample_out[0] >> 3;
                sample_out[0] = val;
                sample_out[1] = val;
                break;
            }
            case 2: {
                // 2. Apply gain, then stereo mix input left and right, only int operations
                // Apply attenuation before mixing to prevent overflow
                // Works well!
                int16_t val = (int16_t)((sample_out[0] >> 1) + (sample_out[1] >> 1));
                sample_out[0] = applyGain_int(val);
                sample_out[1] = sample_out[0];
                break;
            }
            case 3: {
                // 3. Apply first order high-pass filter
                int16_t input_val = sample_out[0];
                int16_t gain_val = applyGain_float(input_val);
                float y0 = processFirstOrderHP(gain_val);
                sample_out[0] = (int16_t)constrain(roundf(y0), -32768, 32767);
                sample_out[1] = sample_out[0];
                break;
            }
            case 4: {
                // 4. Apply 2nd-order Biquad HP-filter using float math, then apply float gain
                static int print_c4 = 0;
                int16_t input_val = sample_out[0];
                int16_t gain_val = applyGain_float(input_val);
                float y0 = processBiquad(gain_val);
                if (print_c4 < 20) {
                    Serial.printf("[DSP4] idx: %d | raw: %d | gain: %d | out: %.2f\n", print_c4, input_val, gain_val, y0);
                    print_c4++;
                }
                sample_out[0] = (int16_t)y0;
                sample_out[1] = sample_out[0];
                break;
            }
            case 5:
            default: {
                // 5. Apply 2nd-order Biquad HP-filter using integer-only math, then apply integer gain
                static int print_c5 = 0;
                int16_t input_val = sample_out[0];
                int16_t gain_val = applyGain_int(input_val);
                int16_t y0 = processBiquadInt(gain_val);
                if (print_c5 < 20) {
                    Serial.printf("[DSP5] idx: %d | raw: %d | gain: %d | out: %d\n", print_c5, input_val, gain_val, y0);
                    print_c5++;
                }
                sample_out[0] = y0;
                sample_out[1] = sample_out[0];
                break;
            }
        }
        return writeI2SSample(sample_out[0], sample_out[1], bits);
    }
    
private:
    int currentSampleRate;
    float alpha_200hz = 0.0f;
    float volumeGain = 0.1f;
    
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
            .use_apll = APLL_ENABLE,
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

    void CalculateFilterCoefficients(float cutoff_hz = 200.0f) {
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

        Serial.printf("[Filter] Rate: %d | Cutoff: %.1f Hz | 1st-Order Alpha: %.6f\n", 
                      currentSampleRate, cutoff_hz, hp1_alpha);
        Serial.printf("[Filter] 2nd-Order Float: a=[%.6f, %.6f, %.6f], b=[%.6f, %.6f]\n", 
                      bq_a0, bq_a1, bq_a2, bq_b1, bq_b2);
    }
};

#endif // AUDIO_OUTPUT_H
