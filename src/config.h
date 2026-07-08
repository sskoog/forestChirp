#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

#define DEBUG_NO_SLEEP 1 // Set to 1 to disable deep sleep and enable active serial debugging

// ESP32-S3 Pin Definitions (Seeed Studio XIAO ESP32-S3 Pinout)
// Note: Pins D8 (SCK/GPIO 7), D9 (MISO/GPIO 8), and D10 (MOSI/GPIO 9) are fully reserved for LoRa SPI.
#define I2S_BCLK      D5  // GPIO 6 (Silkscreen D5) - Moved to D5 to free D4 for LoRa RF_SW
#define I2S_LRCK      D7  // GPIO 44 (Silkscreen D7) - Relocated to free D10 for LoRa
#define I2S_DOUT      D6  // GPIO 43 (Silkscreen D6) - Relocated to free D9 for LoRa
#define AMP_SD_PIN    D9  // GPIO 8 (Silkscreen D9) - Shared MISO / Mute / Vbat pin.

#define BUTTON_PIN    21  // GPIO 21 - Onboard Wio-SX1262 User Button (active LOW) to avoid D3 CS conflict
#define LED_PIN       48  // GPIO 48 - Onboard Wio-SX1262 Green LED (active HIGH) to avoid D5 conflict
#define BATTERY_ADC_PIN D9  // Triple-use pin (GPIO 8 / D9) acts as battery ADC input when unmuted

// Potentiometer Wiper Pins (Analog/ADC inputs)
#if (NODE_ID == 0)
    #define POT1_PIN     D5   // GPIO 6 (freed BCLK)
    // #define POT2_PIN     D9   // Disabled: removed pin-sharing with LoRa MISO
    #define VIRTUAL_3V3_PIN1 D7   // GPIO 44 (freed LRCK) - Virtual 3.3V power source 1
    #define VIRTUAL_3V3_PIN2 D6   // GPIO 43 (freed DOUT) - Virtual 3.3V power source 2
#else
    // Disconnected when LoRa is active to avoid D0/D1 conflicts. Values controlled digitally.
    //#define POT1_PIN     D1   // GPIO 2 (Silkscreen D1)
    //#define POT2_PIN     D0   // GPIO 1 (Silkscreen D0)
#endif

// Wio-SX1262 LoRa Shield Pin Assignments
#define LORA_DIO1     D0   // GPIO 1 (Pin 1 of J1)
#define LORA_BUSY     D1   // GPIO 2 (Pin 2 of J1)
#define LORA_RST      D2   // GPIO 3 (Pin 3 of J1) - Dedicated Reset pin
#define LORA_NSS      D3   // GPIO 4 (Pin 4 of J1)
#define LORA_RF_SW    D4   // GPIO 5 (Pin 5 of J1) - Shared with old BCLK
#define LORA_SCK      D8   // GPIO 7 (Pin 6 of J2)
#define LORA_MISO     D9   // GPIO 8 (Pin 5 of J2)
#define LORA_MOSI     D10  // GPIO 9 (Pin 4 of J2)

// Configuration Parameters
#define HIGH_PASS_FREQ  200.0f  // Configurable digital high-pass filter cutoff in Hz (set to 150 Hz)
#define I2S_BIT_DEPTH   16      // Default I2S bit depth (16, 24, or 32 bits)
#define PLAY_INTERVAL   15000   // (ms) Sleep interval between playbacks (15 seconds in ms)
#define OTA_TIMEOUT     900000  // (ms) OTA mode inactive timeout (15 minutes in ms)

// Logarithmic Volume Bounds
#define VOLUME_LOG_MIN         0.01f  // Minimum audible volume gain limit
#define VOLUME_LOG_MAX         0.5f   // Maximum output volume gain limit
#define VOLUME_DEFAULT         0.2f   // Default output volume gain 

// Button Debounce & Timing Configs
#define BUTTON_DEBOUNCE_MS     100   // Debounce filter time in ms
#define BUTTON_CLICK_TIMEOUT   400   // Multiple clicks collection window in ms
#define BUTTON_LONG_PRESS_MS   3000  // Duration required for a long-press in ms

// Battery Divider Constants (Dual-Use Telemetry)
// PCBA has a 100k pull-up (R23) and 1k series resistor (R26) in series.
// We permanently connect a 22k pull-down to Ground from the Mute header.
#define BATTERY_R_UP    101000.0f   // 100k (R23) + 1k (R26) = 101k Ohm
#define BATTERY_R_DOWN  22000.0f    // 22k Ohm external pull-down
#define BATTERY_DIVIDER_RATIO ((BATTERY_R_UP + BATTERY_R_DOWN) / BATTERY_R_DOWN) // (101 + 22) / 22 = 5.5909 ratio

// Wireless Synchronization Mode Switches
// 0 = Normal/Local Playback Mode (independent offline playback)
// 1 = LoRa Clock Synchronization Mode
// 2 = ESP-NOW Clock Synchronization Mode
#define TIME_SYNC_MODE  1  // Default to 1 (LoRa Clock Sync) for Config 2

// Node ID Configuration (0 = Master, 1, 2, 3, 4 = Slaves)
#define NODE_ID         0

// Node Role for Synchronization (derived automatically from NODE_ID)
#define TIME_SYNC_MASTER (NODE_ID == 0)

// Onboard file to play during synchronized triggers (placed in LittleFS /data)
#define SYNC_PLAY_FILE "/forest_sound.mp3"

#endif // CONFIG_H
