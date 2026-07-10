#include "ota.h"
#include "config.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <AudioGeneratorMP3.h>
#include <LittleFS.h>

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
  <title>forestChirp Node Manager</title>
  <style>
    body { font-family: -apple-system, sans-serif; background: #0f172a; color: #f8fafc; text-align: center; padding: 20px; margin: 0; }
    .card { background: rgba(30, 41, 59, 0.7); backdrop-filter: blur(10px); border: 1px solid rgba(255,255,255,0.05); padding: 30px; border-radius: 16px; max-width: 500px; margin: 40px auto; box-shadow: 0 10px 15px -3px rgba(0,0,0,0.3); }
    h2 { margin-top: 0; color: #38bdf8; font-weight: 700; letter-spacing: -0.5px; }
    .stat-row { display: flex; justify-content: space-between; margin-bottom: 8px; font-size: 14px; color: #94a3b8; }
    .progress-bar { background: #334155; border-radius: 100px; height: 12px; overflow: hidden; margin-bottom: 25px; border: 1px solid rgba(255,255,255,0.05); }
    .progress-fill { background: linear-gradient(90deg, #38bdf8, #818cf8); width: 0%; height: 100%; transition: width 0.3s ease; }
    .section-title { text-align: left; font-size: 16px; font-weight: 600; color: #e2e8f0; margin: 25px 0 10px 0; border-bottom: 1px solid rgba(255,255,255,0.05); padding-bottom: 8px; }
    .file-list { text-align: left; background: rgba(15, 23, 42, 0.4); border-radius: 8px; overflow: hidden; margin-bottom: 20px; border: 1px solid rgba(255,255,255,0.03); }
    .file-item { display: flex; justify-content: space-between; align-items: center; padding: 12px 16px; border-bottom: 1px solid rgba(255,255,255,0.03); font-size: 14px; }
    .file-item:last-child { border-bottom: none; }
    .file-info { display: flex; flex-direction: column; }
    .file-name { color: #f1f5f9; font-weight: 500; word-break: break-all; }
    .file-size { color: #64748b; font-size: 12px; margin-top: 2px; }
    .btn-delete { background: rgba(239, 68, 68, 0.1); color: #f87171; border: 1px solid rgba(239, 68, 68, 0.2); padding: 6px 12px; border-radius: 6px; font-size: 12px; cursor: pointer; transition: all 0.2s; }
    .btn-delete:hover { background: #ef4444; color: white; }
    .btn-action { background: linear-gradient(135deg, #0284c7, #3b82f6); color: white; border: none; padding: 12px 24px; border-radius: 8px; font-weight: bold; cursor: pointer; width: 100%; transition: opacity 0.2s; box-shadow: 0 4px 6px -1px rgba(2, 132, 199, 0.3); }
    .btn-action:hover { opacity: 0.95; }
    .file-label { display: block; background: rgba(255, 255, 255, 0.02); border: 2px dashed rgba(255, 255, 255, 0.1); padding: 25px; border-radius: 8px; cursor: pointer; margin-bottom: 15px; transition: border-color 0.2s, background 0.2s; }
    .file-label:hover { border-color: #38bdf8; background: rgba(56, 189, 248, 0.02); }
    .upload-progress { background: #1e293b; border-radius: 100px; height: 8px; overflow: hidden; margin-top: 15px; display: none; }
    .upload-fill { background: #38bdf8; width: 0%; height: 100%; }
    input[type=file] { display: none; }
    .empty-state { padding: 30px; text-align: center; color: #64748b; font-style: italic; font-size: 14px; }
    .tab-container { display: flex; background: rgba(15, 23, 42, 0.5); padding: 4px; border-radius: 8px; margin-bottom: 25px; border: 1px solid rgba(255,255,255,0.03); }
    .tab-btn { flex: 1; padding: 10px; border-radius: 6px; border: none; background: transparent; color: #94a3b8; font-weight: 600; cursor: pointer; font-size: 14px; transition: all 0.2s; }
    .tab-btn.active { background: #1e293b; color: #38bdf8; box-shadow: 0 2px 4px rgba(0,0,0,0.1); }
    .tab-content { display: none; }
    .tab-content.active { display: block; }
  </style>
</head>
<body>
  <div class='card'>
    <h2>forestChirp Node Manager</h2>
    
    <div class='tab-container'>
      <button class='tab-btn active' onclick='switchTab(event, "file-tab")'>Sound Files</button>
      <button class='tab-btn' onclick='switchTab(event, "firmware-tab")'>System Update</button>
    </div>

    <!-- Storage Statistics -->
    <div class='stat-row'>
      <span>Storage Usage</span>
      <span id='storage-text'>Calculating...</span>
    </div>
    <div class='progress-bar'>
      <div class='progress-fill' id='storage-bar'></div>
    </div>

    <!-- Sound Files Tab -->
    <div id='file-tab' class='tab-content active'>
      <div class='section-title'>On-Board Sound Files</div>
      <div class='file-list' id='file-list-container'>
        <div class='empty-state'>Scanning storage...</div>
      </div>
      
      <div class='section-title'>Upload New Sound File (.mp3)</div>
      <form id='file-upload-form'>
        <label class='file-label' for='file-input'>
          <span id='file-label-text'>Drag & Drop or click to choose MP3</span>
        </label>
        <input type='file' id='file-input' accept='.mp3' required>
        <button type='submit' class='btn-action'>Upload Sound</button>
      </form>
      <div class='upload-progress' id='file-progress-container'>
        <div class='upload-fill' id='file-progress-fill'></div>
      </div>
    </div>

    <!-- Firmware Tab -->
    <div id='firmware-tab' class='tab-content'>
      <div class='section-title'>Flash System Update (.bin)</div>
      <p style='color: #94a3b8; font-size: 13px; text-align: left; margin-bottom: 20px;'>
        <strong>Warning:</strong> Flashing raw firmware is performed at factory level. If the upload is interrupted, the node must be manually reflashed via USB.
      </p>
      <form id='firmware-upload-form'>
        <label class='file-label' for='firmware-input'>
          <span id='firmware-label-text'>Choose Firmware/LittleFS image (.bin)</span>
        </label>
        <input type='file' id='firmware-input' accept='.bin' required>
        <button type='submit' class='btn-action'>Flash Update</button>
      </form>
      <div class='upload-progress' id='firmware-progress-container'>
        <div class='upload-fill' id='firmware-progress-fill'></div>
      </div>
    </div>

    <p id='status' style='margin-top: 20px; font-size: 14px; color: #38bdf8; font-weight: 500;'></p>
  </div>

  <script>
    function switchTab(e, tabId) {
      document.querySelectorAll('.tab-btn').forEach(btn => btn.classList.remove('active'));
      document.querySelectorAll('.tab-content').forEach(content => content.classList.remove('active'));
      e.currentTarget.classList.add('active');
      document.getElementById(tabId).classList.add('active');
      status.textContent = '';
    }

    const fileInput = document.getElementById('file-input');
    const fileLabelText = document.getElementById('file-label-text');
    const firmwareInput = document.getElementById('firmware-input');
    const firmwareLabelText = document.getElementById('firmware-label-text');
    const status = document.getElementById('status');

    fileInput.addEventListener('change', () => {
      fileLabelText.textContent = fileInput.files[0] ? fileInput.files[0].name : 'Choose MP3';
    });
    firmwareInput.addEventListener('change', () => {
      firmwareLabelText.textContent = firmwareInput.files[0] ? firmwareInput.files[0].name : 'Choose Bin File';
    });

    // Load status and file list
    async function loadStatus() {
      try {
        const response = await fetch('/api/status');
        const data = await response.json();
        
        // Update storage stats
        const usedMB = (data.used / (1024*1024)).toFixed(2);
        const totalMB = (data.total / (1024*1024)).toFixed(2);
        const pct = ((data.used / data.total) * 100).toFixed(1);
        document.getElementById('storage-text').textContent = `${usedMB} MB / ${totalMB} MB (${pct}%)`;
        document.getElementById('storage-bar').style.width = pct + '%';
        
        // Build file list
        const container = document.getElementById('file-list-container');
        if (data.files.length === 0) {
          container.innerHTML = "<div class='empty-state'>No audio files on node.</div>";
          return;
        }
        
        let html = '';
        data.files.forEach(f => {
          const sz = (f.size / 1024).toFixed(1);
          html += `
            <div class='file-item'>
              <div class='file-info'>
                <span class='file-name'>${f.name}</span>
                <span class='file-size'>${sz} KB</span>
              </div>
              <button class='btn-delete' onclick="deleteFile('${f.name}')">Delete</button>
            </div>
          `;
        });
        container.innerHTML = html;
      } catch (err) {
        console.error("Failed to load status", err);
      }
    }

    // Delete file
    async function deleteFile(name) {
      if (!confirm(`Are you sure you want to delete ${name}?`)) return;
      status.textContent = `Deleting ${name}...`;
      try {
        const response = await fetch(`/api/delete?file=${encodeURIComponent(name)}`, { method: 'POST' });
        if (response.ok) {
          status.innerHTML = "<span style='color: #4ade80;'>Deleted successfully</span>";
          loadStatus();
        } else {
          status.innerHTML = "<span style='color: #f87171;'>Deletion failed</span>";
        }
      } catch (err) {
        status.innerHTML = "<span style='color: #f87171;'>Error deleting file</span>";
      }
    }

    // Handle forms
    setupUploadForm('file-upload-form', 'file-input', '/upload', 'file-progress-container', 'file-progress-fill');
    setupUploadForm('firmware-upload-form', 'firmware-input', '/update', 'firmware-progress-container', 'firmware-progress-fill');

    function setupUploadForm(formId, inputId, endpoint, progressContainerId, progressFillId) {
      const form = document.getElementById(formId);
      const input = document.getElementById(inputId);
      const progContainer = document.getElementById(progressContainerId);
      const progFill = document.getElementById(progressFillId);

      form.addEventListener('submit', e => {
        e.preventDefault();
        if (!input.files[0]) return;

        const formData = new FormData();
        formData.append(endpoint === '/update' ? 'update' : 'file', input.files[0]);

        progContainer.style.display = 'block';
        status.textContent = 'Uploading...';

        const xhr = new XMLHttpRequest();
        xhr.open('POST', endpoint, true);

        xhr.upload.addEventListener('progress', e => {
          if (e.lengthComputable) {
            const percent = Math.round((e.loaded / e.total) * 100);
            progFill.style.width = percent + '%';
            status.textContent = `Uploading: ${percent}%`;
          }
        });

        xhr.onload = () => {
          progContainer.style.display = 'none';
          progFill.style.width = '0%';
          if (xhr.status === 200) {
            status.innerHTML = "<span style='color: #4ade80;'>Upload successful!</span>";
            if (endpoint === '/update') {
              status.innerHTML += " <span style='color: #38bdf8;'>Rebooting node...</span>";
              setTimeout(() => location.reload(), 5000);
            } else {
              loadStatus();
            }
          } else {
            status.innerHTML = "<span style='color: #f87171;'>Upload failed!</span>";
          }
        };

        xhr.send(formData);
      });
    }

    // Initial load
    loadStatus();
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

  server.on("/api/status", HTTP_GET, []() {
    String json = "{\"total\":" + String(LittleFS.totalBytes()) + 
                  ",\"used\":" + String(LittleFS.usedBytes()) + 
                  ",\"files\":[";
    
    File root = LittleFS.open("/", "r");
    File file = root.openNextFile();
    bool first = true;
    while (file) {
        if (!first) json += ",";
        String filename = String(file.name());
        if (filename.startsWith("/")) {
            filename = filename.substring(1);
        }
        json += "{\"name\":\"" + filename + "\",\"size\":" + String(file.size()) + "}";
        first = false;
        file = root.openNextFile();
    }
    json += "]}";
    server.send(200, "application/json", json);
  });

  server.on("/api/delete", HTTP_POST, []() {
    String filename = server.arg("file");
    if (!filename.startsWith("/")) {
        filename = "/" + filename;
    }
    if (LittleFS.exists(filename)) {
        if (LittleFS.remove(filename)) {
            server.send(200, "text/plain", "DELETED");
            Serial.printf("[OTA] Deleted file: %s\n", filename.c_str());
        } else {
            server.send(500, "text/plain", "FAILED TO DELETE");
        }
    } else {
        server.send(404, "text/plain", "FILE NOT FOUND");
    }
  });

  server.on("/upload", HTTP_POST, []() {
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", "OK");
  }, []() {
    HTTPUpload& upload = server.upload();
    static File uploadFile;
    if (upload.status == UPLOAD_FILE_START) {
        String filename = upload.filename;
        if (!filename.startsWith("/")) {
            filename = "/" + filename;
        }
        Serial.printf("[OTA] Writing individual file: %s\n", filename.c_str());
        uploadFile = LittleFS.open(filename, "w");
    } else if (upload.status == UPLOAD_FILE_WRITE) {
        if (uploadFile) {
            uploadFile.write(upload.buf, upload.currentSize);
        }
    } else if (upload.status == UPLOAD_FILE_END) {
        if (uploadFile) {
            uploadFile.close();
            Serial.printf("[OTA] Wrote %u bytes\n", upload.totalSize);
        }
    }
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
