#include "ota.h"
#include "config.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <AudioGeneratorMP3.h>

// External pipeline pointers defined in main.cpp or libraries
extern WebServer server;
extern AudioGeneratorMP3 *mp3;

bool otaModeActive = false;
uint32_t otaStartTime = 0;

const char indexHtml[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html>
<head>
  <meta name='viewport' content='width=device-width, initial-scale=1.0'>
  <title>forestChirp Node OTA</title>
  <style>
    body { font-family: -apple-system, sans-serif; background: #0f172a; color: #f8fafc; text-align: center; padding: 20px; }
    .card { background: #1e293b; padding: 30px; border-radius: 12px; max-width: 400px; margin: 40px auto; box-shadow: 0 4px 6px -1px rgba(0,0,0,0.1); }
    h2 { margin-top: 0; color: #38bdf8; }
    .btn { background: #0284c7; color: white; border: none; padding: 12px 24px; border-radius: 6px; font-weight: bold; cursor: pointer; width: 100%; transition: background 0.2s; }
    .btn:hover { background: #0369a1; }
    input[type=file] { display: none; }
    .file-label { display: block; background: rgba(255, 255, 255, 0.1); border: 2px dashed rgba(255, 255, 255, 0.2); padding: 20px; border-radius: 8px; cursor: pointer; margin-bottom: 15px; }
    .file-label:hover { background: rgba(255, 255, 255, 0.15); }
    .progress-bar { background: #334155; border-radius: 100px; height: 10px; overflow: hidden; margin-top: 20px; display: none; }
    .progress-fill { background: #38bdf8; width: 0%; height: 100%; transition: width 0.1s; }
  </style>
</head>
<body>
  <div class='card'>
    <h2>forestChirp OTA</h2>
    <p style='color: #94a3b8; font-size: 14px; margin-bottom: 25px;'>Upload firmware (.bin) or LittleFS image to update the node</p>
    <form method='POST' action='/update' enctype='multipart/form-data' id='upload-form'>
      <label class='file-label' for='file-input'>
        <span id='file-name'>Choose File (.bin)</span>
      </label>
      <input type='file' name='update' id='file-input' accept='.bin' required>
      <button type='submit' class='btn'>Flash Update</button>
    </form>
    <div class='progress-bar' id='progress-container'>
      <div class='progress-fill' id='progress-fill'></div>
    </div>
    <p id='status' style='margin-top: 15px; font-size: 14px; color: #38bdf8;'></p>
  </div>
  <script>
    const form = document.getElementById('upload-form');
    const fileInput = document.getElementById('file-input');
    const fileName = document.getElementById('file-name');
    const progressContainer = document.getElementById('progress-container');
    const progressFill = document.getElementById('progress-fill');
    const status = document.getElementById('status');
    
    fileInput.addEventListener('change', () => {
      fileName.textContent = fileInput.files[0] ? fileInput.files[0].name : 'Choose File (.bin)';
    });
    
    form.addEventListener('submit', e => {
      e.preventDefault();
      if (!fileInput.files[0]) return;
      
      const formData = new FormData();
      formData.append('update', fileInput.files[0]);
      
      progressContainer.style.display = 'block';
      status.textContent = 'Uploading...';
      
      const xhr = new XMLHttpRequest();
      xhr.open('POST', '/update', true);
      
      xhr.upload.addEventListener('progress', e => {
        if (e.lengthComputable) {
          const percent = Math.round((e.loaded / e.total) * 100);
          progressFill.style.width = percent + '%';
          status.textContent = `Uploading: ${percent}%`;
        }
      });
      
      xhr.onload = () => {
        if (xhr.status === 200 && xhr.responseText === 'OK') {
          status.innerHTML = "<span style='color: #4ade80;'>Update Successful! Rebooting...</span>";
          setTimeout(() => location.reload(), 5000);
        } else {
          status.innerHTML = "<span style='color: #f87171;'>Update Failed!</span>";
        }
      };
      
      xhr.send(formData);
    });
  </script>
</body>
</html>
)rawhtml";

void enterOTAMode() {
  otaModeActive = true;
  otaStartTime = millis();
  
  if (mp3 && mp3->isRunning()) {
    mp3->stop();
  }
  
  Serial.println("[OTA] Starting WiFi SoftAP...");
  WiFi.softAP("forestChirp_OTA", "chirp1234");
  
  IPAddress IP = WiFi.softAPIP();
  Serial.print("[OTA] AP IP Address: ");
  Serial.println(IP);
  
  server.on("/", HTTP_GET, []() {
    server.send(200, "text/html", indexHtml);
  });
  
  server.on("/update", HTTP_POST, []() {
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", (Update.hasError()) ? "FAIL" : "OK");
    delay(1000);
    ESP.restart();
  }, []() {
    HTTPUpload& upload = server.upload();
    if (upload.status == UPLOAD_FILE_START) {
      Serial.printf("[OTA] Beginning upload: %s\n", upload.filename.c_str());
      
      int command = U_FLASH;
      if (upload.filename.indexOf("littlefs") >= 0 || upload.filename.indexOf("spiffs") >= 0) {
        command = U_SPIFFS;
        Serial.println("[OTA] Target partition: Filesystem (LittleFS)");
      } else {
        Serial.println("[OTA] Target partition: Firmware (App)");
      }
      
      if (!Update.begin(UPDATE_SIZE_UNKNOWN, command)) {
        Update.printError(Serial);
      }
    } else if (upload.status == UPLOAD_FILE_WRITE) {
      if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
        Update.printError(Serial);
      }
    } else if (upload.status == UPLOAD_FILE_END) {
      if (Update.end(true)) {
        Serial.printf("[OTA] Upload Success: %u bytes. Rebooting...\n", upload.totalSize);
      } else {
        Update.printError(Serial);
      }
    }
  });
  
  server.begin();
  Serial.println("[OTA] HTTP Server started. Connect to SSID 'forestChirp_OTA' and visit http://192.168.4.1");
}

void handleOTAServer() {
  server.handleClient();
  
  // Breath LED during OTA mode
  float breath = (exp(sin(millis() / 2000.0 * PI)) - 0.36787944) * 108.0;
  analogWrite(LED_PIN, (int)breath);
}

void checkOtaTimeout() {
  if (millis() - otaStartTime > OTA_TIMEOUT) {
    Serial.println("[OTA] Inactivity timeout. Rebooting to normal mode.");
    delay(100);
    ESP.restart();
  }
}
