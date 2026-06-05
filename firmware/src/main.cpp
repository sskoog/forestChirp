#include <Arduino.h>
#include <LittleFS.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>
#include <RadioLib.h>
#include "forest_protocol.h"

// ESP32-S3 Pin Definitions
#define I2S_BCLK      8
#define I2S_LRCK      9
#define I2S_DOUT      10
#define AMP_SD_PIN    3

// Node specific ID (0 is broadcast, 1 is Master, 2-5 are followers)
uint8_t MY_NODE_ID = 2; // Example follower ID

// Audio Components
AudioGeneratorMP3 *mp3;
AudioFileSourceLittleFS *file;
AudioOutputI2S *out;

// SX1262 has the following connections on the Seeed Studio XIAO ESP32S3
// NSS: 41, DIO1: 39, NRST: 42, BUSY: 40
SX1262 radio = new Module(41, 39, 42, 40);

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000); // Wait for serial monitor

  Serial.println("\n--- forestChirp Node Starting ---");

  // Setup Amplifier Shutdown Pin
  pinMode(AMP_SD_PIN, OUTPUT);
  digitalWrite(AMP_SD_PIN, LOW); // Keep amp muted on boot

  // Initialize LittleFS
  if (!LittleFS.begin(false)) {
    Serial.println("LittleFS Mount Failed. Formatting...");
    LittleFS.begin(true);
  }

  // Initialize Audio
  audioLogger = &Serial;
  file = new AudioFileSourceLittleFS();
  out = new AudioOutputI2S();
  out->SetPinout(I2S_BCLK, I2S_LRCK, I2S_DOUT);
  mp3 = new AudioGeneratorMP3();

  // Initialize LoRa
  Serial.print("[SX1262] Initializing ... ");
  int state = radio.begin(LORA_FREQ, LORA_BW, LORA_SF, LORA_CR, LORA_SYNC_WORD, LORA_POWER, LORA_PREAMBLE);
  
  if (state == RADIOLIB_ERR_NONE) {
    // Configure hardware node address filtering
    radio.setNodeAddress(MY_NODE_ID);
    radio.setBroadcastAddress(NODE_ID_BROADCAST);
    Serial.println("success!");
  } else {
    Serial.print("failed, code ");
    Serial.println(state);
  }
}

void loop() {
  // If mp3 is running, process audio chunk
  if (mp3->isRunning()) {
    if (!mp3->loop()) {
      mp3->stop();
      digitalWrite(AMP_SD_PIN, LOW); // Mute amp when done
      Serial.println("Audio playback finished");
    }
  }

  // Add LoRa scheduled wakeup logic and Deep Sleep logic here
}
