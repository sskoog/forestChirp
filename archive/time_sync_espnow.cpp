#include "time_sync_espnow.h"
#include <WiFi.h>
#include <esp_now.h>

namespace TimeSyncEspNow {

    // Module internal state variables
    static bool isMasterNode = false;
    static bool synchronized = false;
    static int32_t clockOffset = 0; // masterTime = localTime + clockOffset
    static uint32_t lastSyncTime = 0;
    static uint32_t lastRequestTime = 0;
    static uint32_t requestSequence = 0;

    // Trigger state variables
    static char pendingPlayFile[32] = {0};
    static uint32_t pendingPlayMasterTime = 0;
    static bool hasPendingPlay = false;

    // Buffer to receive packets asynchronously from ISR callback
    static volatile bool packetReceived = false;
    static uint8_t lastSenderMac[6];
    static SyncPacket rxPacket;
    static uint32_t rxLocalTime = 0;

    // Broadcast MAC address
    static const uint8_t broadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

    // Forward declaration of ESP-NOW receive callback
    static void onDataRecv(const uint8_t * mac_addr, const uint8_t *data, int len);

    // Private helper to send ESP-NOW packets
    static void sendPacket(const uint8_t* mac, SyncPacket* packet) {
        // Attempt to add peer (ignoring harmless duplicate error)
        esp_now_peer_info_t peerInfo;
        memset(&peerInfo, 0, sizeof(peerInfo));
        memcpy(peerInfo.peer_addr, mac, 6);
        peerInfo.channel = 0; // Use current channel
        peerInfo.encrypt = false;
        esp_now_add_peer(&peerInfo);

        esp_now_send(mac, (const uint8_t*)packet, sizeof(SyncPacket));
    }

    bool init(bool isMaster) {
        isMasterNode = isMaster;
        synchronized = isMaster; // Master is always synchronized with itself
        clockOffset = 0;
        lastSyncTime = millis();
        hasPendingPlay = false;
        packetReceived = false;

        // 1. Initialize Wi-Fi in Station Mode (needed for ESP-NOW)
        WiFi.mode(WIFI_STA);
        WiFi.disconnect();

        // 2. Initialize ESP-NOW
        if (esp_now_init() != ESP_OK) {
            Serial.println("[ESP-NOW] Init failed");
            return false;
        }

        // 3. Register receive callback
        esp_now_register_recv_cb(onDataRecv);

        Serial.printf("[ESP-NOW] Initialized successfully. Role: %s | MAC: %s\n", 
                      isMaster ? "MASTER" : "SLAVE", WiFi.macAddress().c_str());
        return true;
    }

    static void onDataRecv(const uint8_t * mac_addr, const uint8_t *data, int len) {
        if (len == sizeof(SyncPacket)) {
            rxLocalTime = millis(); // Record exact receipt time in ISR
            memcpy((uint8_t*)&rxPacket, data, sizeof(SyncPacket));
            memcpy(lastSenderMac, mac_addr, 6);
            packetReceived = true;
        }
    }

    void update() {
        // Process any packet received asynchronously
        if (packetReceived) {
            packetReceived = false; // Reset flag
            uint32_t t3 = rxLocalTime;

            if (isMasterNode) {
                if (rxPacket.type == PacketType::SYNC_REQUEST) {
                    // Prepare NTP-style response
                    SyncPacket response;
                    response.type = PacketType::SYNC_RESPONSE;
                    response.seq = rxPacket.seq;
                    response.t0 = rxPacket.t0; // Echo slave's send time
                    response.t1 = t3;          // Receipt time
                    response.t2 = millis();     // Transmit time

                    sendPacket(lastSenderMac, &response);
                }
            } 
            else {
                if (rxPacket.type == PacketType::SYNC_RESPONSE && rxPacket.seq == requestSequence) {
                    // NTP offset calculation
                    int32_t rtt = (int32_t)(t3 - rxPacket.t0) - (int32_t)(rxPacket.t2 - rxPacket.t1);
                    int32_t latency = rtt / 2;
                    
                    // Master time at t3: rxPacket.t2 + latency
                    int32_t currentOffset = (int32_t)(rxPacket.t2 + latency) - (int32_t)t3;

                    if (!synchronized) {
                        clockOffset = currentOffset;
                        synchronized = true;
                    } else {
                        // Exponential moving average filter
                        clockOffset = (int32_t)(0.8f * clockOffset + 0.2f * currentOffset);
                    }
                    lastSyncTime = t3;
                }
                else if (rxPacket.type == PacketType::PLAY_TRIGGER) {
                    // Trigger from master
                    strncpy(pendingPlayFile, rxPacket.filename, sizeof(pendingPlayFile) - 1);
                    pendingPlayMasterTime = rxPacket.playTime;
                    hasPendingPlay = true;
                    Serial.printf("[ESP-NOW] Play trigger received: %s at master time: %u\n", 
                                  pendingPlayFile, pendingPlayMasterTime);
                }
            }
        }

        // Slave Periodic Request Logic
        if (!isMasterNode) {
            uint32_t now = millis();
            // Send request every 2 seconds to maintain synchronization
            if (now - lastRequestTime > 2000) {
                SyncPacket request;
                request.type = PacketType::SYNC_REQUEST;
                request.seq = ++requestSequence;
                request.t0 = now;

                sendPacket(broadcastMac, &request);
                lastRequestTime = now;
            }
        }
    }

    uint32_t getMasterTime() {
        // Returns Master time.
        // If time is not synchronized, clockOffset should be 0, hence, returning the local time.
        if (isMasterNode) {
            return millis();
        }
        return millis() + clockOffset;
    }

    bool isSynced() {
        if (isMasterNode) return true;
        // Mark out of sync if no reply received for 8 seconds
        if (millis() - lastSyncTime > 8000) {
            synchronized = false;
        }
        return synchronized;
    }

    int32_t getClockOffset() {
        return clockOffset;
    }

    void broadcastPlayTrigger(const char* filename, uint32_t delayMs) {
        if (!isMasterNode) return;

        uint32_t targetMasterTime = getMasterTime() + delayMs;

        SyncPacket trigger;
        trigger.type = PacketType::PLAY_TRIGGER;
        trigger.seq = 0;
        trigger.playTime = targetMasterTime;
        strncpy(trigger.filename, filename, sizeof(trigger.filename) - 1);

        // Broadcast to all nodes
        sendPacket(broadcastMac, &trigger);

        // Also schedule locally on the master
        strncpy(pendingPlayFile, filename, sizeof(pendingPlayFile) - 1);
        pendingPlayMasterTime = targetMasterTime;
        hasPendingPlay = true;

        Serial.printf("[ESP-NOW] Master broadcasted play trigger: %s at time: %u\n", filename, targetMasterTime);
    }

    bool checkPlayTrigger(char* filenameOut, uint32_t& triggerTimeOut) {
        if (hasPendingPlay) {
            strncpy(filenameOut, pendingPlayFile, 31);
            filenameOut[31] = '\0';
            
            if (isMasterNode) {
                triggerTimeOut = pendingPlayMasterTime;
            } else {
                triggerTimeOut = pendingPlayMasterTime - clockOffset;
            }
            
            hasPendingPlay = false;
            return true;
        }
        return false;
    }

} // namespace TimeSyncEspNow
