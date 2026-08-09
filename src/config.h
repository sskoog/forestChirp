#ifndef CONFIG_H
#define CONFIG_H
#include <Arduino.h>
#include "logger.h"

// ---------------- Node ID ---------------- //
// Mapping node names to physical location (for documentation)
// Nodes are named "NODE_A", "NODE_B", "NODE_C", "NODE_D", "NODE_E"
// Mapping of function, and what COM-port on SS-S9 to expect them:
// NODE_A = Master  = COM10
// NODE_B = Slave 1 = COM11 
// NODE_C = Slave 2 = COM12
// NODE_D = Slave 3 = COM13
// NODE_E = Slave 4 = COM14
#define NODE_A          0
#define NODE_B          1
#define NODE_C          2
#define NODE_D          3
#define NODE_E          4

// SELECT what node to compile for 
// (default fallback if not defined by build flags)
#ifndef NODE_ID
#define NODE_ID         NODE_A
#endif

// Playback mode state machine
enum PlaybackMode {
    PLAYBACK_MODE_LOCAL = 0,     // Local playback only, LORA and WiFi off
    PLAYBACK_MODE_LORA = 1,      // Local playback and LORA communication enabled (default)
    PLAYBACK_MODE_DLNA = 2       // DLNA via WiFi, single-node. LORA disabled.
};
extern volatile PlaybackMode currentPlaybackMode;

// Node Role for Synchronization (derived automatically from NODE_ID)
#define TIME_SYNC_MASTER (NODE_ID == NODE_A)

// ---------------- Sleep and power save settings ---------------- //
// Set to 1 to disable deep sleep and enable active serial debugging
#define DEBUG_NO_SLEEP 1 

// Enable Octal PSRAM functions
#define ENABLE_PSRAM 0

// Enable external Micro-SD card support
#define ENABLE_SD_CARD 0

// Enable DLNA MediaRenderer features (WiFi, WebServer, SSDP, and UPNP control)
#define ENABLE_DLNA 1

// CPU clock frequency scaling configurations
// CPU_FCK_HIGH: Used during active playback (PLAY)
#define CPU_FCK_HIGH 240
// CPU_FCK_MED: Used during active standby (STANDBY) to keep USB CDC alive
#define CPU_FCK_MED  80
// CPU_FCK_LOW: Used during low-power sleep (IDLE)
// CAUTION! This clock rate will make the USB to fail!
#define CPU_FCK_LOW  20

// Battery SOC Thresholds for 3S Li-ion Pack (open-circuit voltage)
#define BATTERY_MAX_VOLTAGE 12.75f      // == 100% SOC (4.25V per cell)
#define BATTERY_HIGH_SOC_VOLTAGE 11.70f // >= 70% SOC (3.90V per cell)
#define BATTERY_LOW_SOC_VOLTAGE  11.10f // < 25% SOC (3.70V per cell)
#define BATTERY_MIN_VOLTAGE 10.50f      // == 0% SOC (3.50V per cell)


// ---------------- LORA radio & com settings ---------------- //
// LoRa RF Settings (Sweden Deployment / Coexistence Config)
#define LORA_FREQUENCY        868.0   // Center carrier frequency in MHz (EU868 band)
#define LORA_BANDWIDTH        125.0   // Channel bandwidth in kHz (125, 250, 500)
#define LORA_SF               7       // Spreading Factor (5 to 12)
#define LORA_CR               5       // Coding Rate (5 = CR 4/5, 6 = CR 4/6, 7 = CR 4/7, 8 = CR 4/8)
#define LORA_SYNC_WORD        0x42    // Custom private sync word (0x42) to isolate from LoRaWAN/Meshtastic
#define LORA_POWER            10      // Output TX power in dBm (-9 to 22)
// Lora power-save and timings
#define LORA_TX_TIMEOUT_MS    300     // Timeout guard in ms to detect missed DIO1 transitions
#define LORA_TX_BLOCK_MAX_MS  250     // Maximum blocking wait time for critical broadcasts (must be > ToA of ~129ms)

// LoRa State Machine & Preamble Tuning
// LoRa states:
//   PLAYING: Active audio playback. 
//   STANDBY: Low-latency for synchronous audio playback. 
//   IDLE:    Low-power (need to wake up from sleep before playback)
#define LORA_STANDBY_TIMEOUT_MS     30000  // Slaves return to IDLE after 30 seconds of inactivity
#define LORA_STANDBY_PREAMBLE_SYMS  8      // Short preamble for standby mode (continuous RX)
#define LORA_IDLE_SLEEP_MS          300    // Idle mode duty cycle sleep in ms (3Hz wakeup cycle)
#define LORA_IDLE_RX_MS             33     // Idle mode duty cycle listen in ms
#define LORA_IDLE_PREAMBLE_SYMS     342    // Preamble symbols covering 350ms (covers 333ms cycle)
// Default delay between LORA-trigger received to audio playback. This needs to cover all latencies in the communication chain, including Node Wakeup, Message processing, on-board file read, and I2S initialization
#define LORA_DEFAULT_PLAYBACK_DELAY_MS 350 

// ---------------- Audio & playback settings ---------------- //
// Audio gain settings
#define VOLUME_LOG_MIN          0.01f   // Minimum audible volume gain limit
#define VOLUME_LOG_MAX          1.0f    // Maximum output volume gain limit
#define VOLUME_DEFAULT          0.02f   // Default output volume gain (low for testing)
// I2S audio and DAC configuration
#define DEFAULT_SAMPLE_RATE     44100   // Hz
#define I2S_BIT_DEPTH           16      // Default I2S bit depth (16, 24, or 32 bits)
#define HIGH_PASS_FREQ          200.0f  // Configurable digital high-pass filter cutoff in Hz
#define HPF_CUTOFF_CENTER       200.0f  // Standard high-pass filter cutoff in Hz (Mono/Mid/Center)
#define HPF_CUTOFF_SIDE         500.0f  // Side channel high-pass filter cutoff in Hz
// Anti-pop configuration
//#define AUDIO_POST_GRACETIME_MS 30      // (ms) Trailing silence period before muting & stopping playback
// Auto-playback settings
#define AUTO_PLAY_INTERVAL      15000   // (ms) Sleep interval between playbacks (15 seconds in ms)

// Onboard file to play during system events
// Define only the prefix of the file name, and it will automagically pick a random file that starts with this prefix
#define SYSTEM_SOUND_INIT        "initialized"
#define SYSTEM_SOUND_BAT_LOW     "battery_low"
#define SYSTEM_SOUND_BAT_HIGH    "battery_high"
#define SYSTEM_SOUND_BAT_MEDIUM  "battery_medium"
#define SYSTEM_SOUND_LORA_OK     "lora_sync_ok"

// Synchronized playback scheduling delay from Master button trigger (in ms)
// --> This needs to be higher than the worst-case LORA sync time, covering Time-on-Air (~130ms) and node wake-up from sleep
//#define LORA_PLAYBACK_DELAY_MS 300  // Not used after code revision 2026-07-12


// ---------------- XIAO communication ---------------- //
#define SERIAL_BAUD_RATE   115200
#define OTA_TIMEOUT        900000  // (ms) OTA mode inactive timeout (15 minutes in ms)


// ---------------- XIAO-S3 (ESP32) pin layout ---------------- //
// ESP32-S3 Pin Definitions (Seeed Studio XIAO ESP32-S3 Pinout)
// Note: Pins D8 (SCK/GPIO 7), D9 (MISO/GPIO 8), and D10 (MOSI/GPIO 9) are fully reserved for LoRa SPI.
#define I2S_BCLK      D5  // GPIO 6 (Silkscreen D5)
#define I2S_DOUT      D4  // GPIO 5 (Silkscreen D4) - Moved off UART TX (D6) to avoid programming conflict
#define I2S_LRCK      D3  // GPIO 4 (Silkscreen D3) - Moved off UART RX (D7) to avoid programming conflict
#define AMP_SD_PIN    D2  // GPIO 3 (Silkscreen D2) - Dedicated pin for TPA Mute / Vsense (moved off shared MISO/D9)

#define BUTTON_PIN    21  // GPIO 21 - Onboard Wio-SX1262 User Button (active LOW)
#define LED_PIN       48  // GPIO 48 - Onboard Wio-SX1262 Green LED (active HIGH)
#define BATTERY_ADC_PIN D2  // Dedicated pin for TPA Mute / Vsense (same as AMP_SD_PIN)

#define SD_CS_PIN        D0   // GPIO 1 (Silkscreen D0) - Dedicated SD Chip Select
#define POT2_PIN         D1   // GPIO 2 (Silkscreen D1) - Unshared analog input

// External Peripherals (Push button with built-in status LED)
#define EXT_BUTTON_PIN   D7   // GPIO 44 (Silkscreen D7) - External push button (active-LOW)
#define EXT_LED_PIN      D6   // GPIO 43 (Silkscreen D6) - External status LED (active-HIGH)

// Wio-SX1262 LoRa Shield Pin Assignments (B2B Connector Underside)
#define LORA_DIO1     39   // GPIO 39
#define LORA_BUSY     40   // GPIO 40
#define LORA_RST      42   // GPIO 42
#define LORA_NSS      41   // GPIO 41
#define LORA_RF_SW    -1   // No external RF switch pin needed (uses internal DIO2)
#define LORA_SCK      D8   // GPIO 7 (Pin 6 of J2)
#define LORA_MISO     D9   // GPIO 8 (Pin 5 of J2)
#define LORA_MOSI     D10  // GPIO 9 (Pin 4 of J2)




bool setCPUfreq(uint32_t freq);

#endif // CONFIG_H
