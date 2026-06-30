#include <Arduino.h>

// Built-in LED on Seeed Studio XIAO ESP32-S3 is on GPIO 21 (Active-Low)
#define LED_PIN 21

uint32_t loopCount = 0;

void setup() {
  // Initialize virtual USB serial
  Serial.begin(115200);
  
  // Wait up to 3 seconds for Serial Monitor to connect (native USB CDC)
  uint32_t startTime = millis();
  while (!Serial && (millis() - startTime < 3000)) {
    delay(10);
  }

  Serial.println("");
  Serial.println("=========================================");
  Serial.println("forestChirp Node - Communication Test");
  Serial.println("=========================================");
  
  // Configure LED pin
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // Turn off (Active-Low)
  
  Serial.println("Initialization complete. Starting loop...");
}

void loop() {
  loopCount++;
  
  // Toggle the LED
  bool ledState = (loopCount % 2 == 0);
  digitalWrite(LED_PIN, ledState ? LOW : HIGH); // LOW is ON, HIGH is OFF
  
  // Print status
  Serial.print("Node Heartbeat #");
  Serial.print(loopCount);
  Serial.print(" | LED State: ");
  Serial.println(ledState ? "ON" : "OFF");
  
  delay(1000);
}
