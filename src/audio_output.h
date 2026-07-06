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
        CalculateFilterCoefficients();
        volumeGain = 0.1f; // Default gain
        x0_prev_int = 0;
        y1_prev_int = 0;
        currentBitsPerSample = 16;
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
        CalculateFilterCoefficients();
        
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
            i2s_write((i2s_port_t)portNo, &s32, sizeof(uint32_t), &written, 0);
        } else if (bits == 24) {
            // Write 24-bit resolution inside 32-bit container (lower 8 bits cleared)
            int32_t frame[2];
            frame[0] = (((int32_t)left) << 16) & 0xffffff00;
            frame[1] = (((int32_t)right) << 16) & 0xffffff00;
            i2s_write((i2s_port_t)portNo, frame, sizeof(frame), &written, 0);
        } else {
            // Write 32-bit stereo sample frame (4 bytes per channel -> 8 bytes total)
            int32_t frame[2];
            frame[0] = ((int32_t)left) << 16;
            frame[1] = ((int32_t)right) << 16;
            i2s_write((i2s_port_t)portNo, frame, sizeof(frame), &written, 0);
        }
        return written > 0;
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
                // 3. Mono: Apply gain only (float operation)
                // Seem to work just as well as INT-only gain
                int16_t val = applyGain_float(sample_out[0]);
                sample_out[0] = val;
                sample_out[1] = val;
                break;
            }
            case 4: {
                // 4. Apply HP-filter on one channel using float math, then apply float gain
                float x0 = (float)sample_out[0];
                float y0 = alpha_200hz * (y1_prev + x0 - x0_prev);
                x0_prev = x0;
                y1_prev = y0;
                
                // Prevent denormal/subnormal FPU stalls by clamping tiny values to absolute zero
                if (fabsf(y1_prev) < 1e-8f) {
                    y1_prev = 0.0f;
                }
                
                float val = y0 * volumeGain;
                sample_out[0] = (int16_t)constrain(roundf(val), -32768, 32767);
                sample_out[1] = sample_out[0];
                break;
            }
            case 5:
            default: {
                // 5. Apply HP-filter on one channel using Q14 fixed-point math, then apply gain in Q15
                // Introduces terrible artifacts (not wanted!)
                int32_t x0 = (int32_t)sample_out[0];
                int32_t y0 = (alpha_200hz_q14 * (y1_prev_int + x0 - x0_prev_int)) >> 14;
                x0_prev_int = x0;
                y1_prev_int = y0;
                int16_t val = applyGain_int((int16_t)y0);
                sample_out[0] = val;
                sample_out[1] = val;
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
    
    // Integer-only high-pass history and coefficient (Q14)
    int32_t alpha_200hz_q14 = 0;
    int32_t x0_prev_int = 0;
    int32_t y1_prev_int = 0;
    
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

    void CalculateFilterCoefficients() {
        float dt = 1.0f / currentSampleRate;
        float RC = 1.0f / (2.0f * PI * 200.0f); // Fixed 200 Hz
        alpha_200hz = RC / (RC + dt);
        alpha_200hz_q14 = (int32_t)roundf(alpha_200hz * 16384.0f);
    }
};

#endif // AUDIO_OUTPUT_H
