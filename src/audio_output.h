#ifndef AUDIO_OUTPUT_H
#define AUDIO_OUTPUT_H

#include <Arduino.h>
#include <AudioOutputI2S.h>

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
    }
    
    void SetHighPassCutoff(float cutoffHz) {
        // Obsoleted by potentiometer modes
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
        
        #ifdef ESP32
        delay(2);
        // Print registers to verify the standard clean 16-bit config
        printI2SRegisters();
        #endif
        
        return true;
    }
    
    virtual bool ConsumeSample(int16_t sample[2]) override {
        switch (currentDspMode) {
            case 1: {
                // 1. Minimal processing: Left channel, scale by 1/4 (divide by 4), NO FLOAT OPERATIONS!
                int16_t val = sample[0] >> 2;
                sample[0] = val; // Mirror mono to both physical outputs
                sample[1] = val;
                return AudioOutputI2S::ConsumeSample(sample);
            }
            case 2: {
                // 2. Only scale gain using the currently implemented method
                float x0 = (float)sample[0];
                float scaled = x0 * volumeGain;
                int16_t filtered = (int16_t)constrain(roundf(scaled), -32768, 32767);
                sample[0] = filtered; // Mirror mono to both physical outputs
                sample[1] = filtered;
                return AudioOutputI2S::ConsumeSample(sample);
            }
            case 3: {
                // 3. Mix input left and right, and then apply gain
                float x0 = (float)((int32_t)sample[0] + sample[1]) / 2.0f;
                float scaled = x0 * volumeGain;
                int16_t filtered = (int16_t)constrain(roundf(scaled), -32768, 32767);
                sample[0] = filtered; // Mirror mono to both physical outputs
                sample[1] = filtered;
                return AudioOutputI2S::ConsumeSample(sample);
            }
            case 4:
            default: {
                // 4. Scale gain and apply HP-filter with fixed cutoff 200 Hz
                float x0 = (float)sample[0];
                float y0 = alpha_200hz * (y1_prev + x0 - x0_prev);
                x0_prev = x0;
                y1_prev = y0;
                
                // Prevent denormal/subnormal FPU stalls by clamping tiny values to absolute zero
                if (fabsf(y1_prev) < 1e-6f) {
                    y1_prev = 0.0f;
                }
                
                float scaled = y0 * volumeGain;
                int16_t filtered = (int16_t)constrain(roundf(scaled), -32768, 32767);
                sample[0] = filtered; // Mirror mono to both physical outputs
                sample[1] = filtered;
                return AudioOutputI2S::ConsumeSample(sample);
            }
        }
    }
    
private:
    int currentSampleRate;
    float alpha_200hz = 0.0f;
    float volumeGain = 0.1f;
    
    // Previous sample variables (history) for floating-point high-pass
    float x0_prev = 0.0f;
    float y1_prev = 0.0f;
    
    void CalculateFilterCoefficients() {
        float dt = 1.0f / currentSampleRate;
        float RC = 1.0f / (2.0f * PI * 200.0f); // Fixed 200 Hz
        alpha_200hz = RC / (RC + dt);
    }
};

#endif // AUDIO_OUTPUT_H
