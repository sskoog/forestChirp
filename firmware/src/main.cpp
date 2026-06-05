#include <Arduino.h>
#include <LittleFS.h>
#include <AudioFileSourceLittleFS.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>
#include <RadioLib.h>

// ESP32-S3 Pin Definitions
#define I2S_BCLK      8
#define I2S_LRCK      9
#define I2S_DOUT      10
#define AMP_SD_PIN    3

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
  int state = radio.begin(868.0, 125.0, 9, 7, 0x12, 22, 8); // Setup params (freq, bw, sf, cr, syncWord, power, preambleLength)
  if (state == RADIOLIB_ERR_NONE) {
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
