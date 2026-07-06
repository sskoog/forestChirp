#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

#define DEBUG_NO_SLEEP 1 // Set to 1 to disable deep sleep and enable active serial debugging

// ESP32-S3 Pin Definitions (Seeed Studio XIAO ESP32-S3 Pinout)
// Note: Pins D8 (SCK/GPIO 7), D9 (MISO/GPIO 8), and D10 (MOSI/GPIO 9) are fully reserved for LoRa SPI.
#define I2S_BCLK      D4  // GPIO 5 (Silkscreen D4)
#define I2S_LRCK      D7  // GPIO 44 (Silkscreen D7) - Relocated to free D10 for LoRa
#define I2S_DOUT      D6  // GPIO 43 (Silkscreen D6) - Relocated to free D9 for LoRa
#define AMP_SD_PIN    D2  // GPIO 3 (Silkscreen D2) - Dual-use Shutdown control (Active-LOW mute/sleep) and Analog Battery voltage telemetry input.

#define BUTTON_PIN    D3  // GPIO 4 (Silkscreen D3) - Active-LOW Button Input (connected to physical GND, shared with LORA_SPI_NSS)
#define LED_PIN       D5  // GPIO 6 (Silkscreen D5) - Active-HIGH Status LED (shared with LORA_RF_SW1)
#define BATTERY_ADC_PIN AMP_SD_PIN  // Dual-use pin (GPIO 3 / D2) acts as battery ADC input when unmuted

// Potentiometer Wiper Pins (Analog/ADC inputs)
#define POT_DSP_PIN   D1  // GPIO 2 (Silkscreen D1) - DSP Mode selection potentiometer wiper
#define POT_VOL_PIN   D0  // GPIO 1 (Silkscreen D0) - Volume control potentiometer wiper (moved to free D8)

// Configuration Parameters
#define HIGH_PASS_FREQ  200.0f  // Configurable digital high-pass filter cutoff in Hz (set to 200 Hz)
#define PLAY_INTERVAL   15000   // Sleep interval between playbacks (15 seconds in ms)
#define OTA_TIMEOUT     900000  // OTA mode inactive timeout (15 minutes in ms)

// Battery Divider Constants (Dual-Use Telemetry)
// PCBA has a 100k pull-up (R23) and 1k series resistor (R26) in series.
// We permanently connect a 22k pull-down to Ground from the Mute header.
#define BATTERY_R_UP    101000.0f   // 100k (R23) + 1k (R26) = 101k Ohm
#define BATTERY_R_DOWN  22000.0f    // 22k Ohm external pull-down
#define BATTERY_DIVIDER_RATIO ((BATTERY_R_UP + BATTERY_R_DOWN) / BATTERY_R_DOWN) // (101 + 22) / 22 = 5.5909 ratio

#endif // CONFIG_H
