#include "time_sync_lora.h"
#include "config.h"
#include "adc.h"
#include "leds_buttons.h"
#include "audio_output.h"
#include "fs_manager.h"
#include <RadioLib.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>

volatile int loraSpiActiveCount = 0;

volatile int16_t activeDqsDegrees = 0;
volatile int16_t activeDfsFreqMh = 0;

struct SpiLock {
    SpiLock() { loraSpiActiveCount++; }
    ~SpiLock() { loraSpiActiveCount--; }
};

extern volatile bool ampIsMuted;
extern FilteredAudioOutputI2S *out;
extern void setTargetVolume_log(float vol);

namespace TimeSyncLoRa {

    volatile int radioMode = 0;

    // Radio instance using custom pins mapped in config.h
    // NSS: LORA_NSS (D3 / GPIO4)
    // DIO1: LORA_DIO1 (D0 / GPIO1)
    // RST: LORA_RST (D2 / GPIO3)
    // BUSY: LORA_BUSY (D1 / GPIO2)
    static Module* radioMod = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY);
    static SX1262 radioModule = radioMod;

    // Module internal state variables
    static bool isMasterNode = false;
    static bool synchronized = false;
    static int32_t clockOffset = 0; // masterTime = localTime + clockOffset
    static uint32_t lastSyncTime = 0;
    static uint32_t lastRequestTime = 0;
    static uint32_t requestSequence = 0;
    static bool slaveWaitingForResponse = false;
    static bool loraInitialized = false;

    // Trigger state variables
    static char pendingPlayFile[32] = {0};
    static uint32_t pendingPlayMasterTime = 0;
    static bool hasPendingPlay = false;

    // Forward declarations of SPI MISO helpers
    inline void prepareSpiMiso();
    inline void restoreSpiMiso();

    // Calculate preamble symbols dynamically at compile time to satisfy the overlap guarantee:
    // Ts_micro = (2^SF) * 1000 / BW_kHz
    // Preamble_symbols = ceil((Sleep_ms + Rx_ms) * 1000 / Ts_micro)
    static constexpr uint32_t TS_MICRO = ((1ULL << LORA_SF) * 1000) / LORA_BANDWIDTH;
    static constexpr uint16_t LORA_PREAMBLE_SYMBOLS = ((LORA_SLEEP_MS + LORA_RX_MS) * 1000 + TS_MICRO - 1) / TS_MICRO;

    static bool loraTxActive = false;
    static int lastTxState = RADIOLIB_ERR_NONE;
    static uint32_t loraTxStartTime = 0;

    bool startNonBlockingTransmit(uint8_t* data, size_t len) {
        if (loraTxActive) {
            return false;
        }
        
        SpiLock lock;
        prepareSpiMiso();
        
        int state = radioModule.standby();
        if (state != RADIOLIB_ERR_NONE) {
            restoreSpiMiso();
            return false;
        }
        radioMode = 1; // IDLE (standby)
        
        state = radioModule.startTransmit(data, len);
        if (state == RADIOLIB_ERR_NONE) {
            loraTxActive = true;
            loraTxStartTime = millis();
            radioMode = 2; // TX
            return true;
        } else {
            restoreSpiMiso();
            return false;
        }
    }

    void checkTxTimeout() {
        if (loraTxActive) {
            // Simple non-blocking check on physical DIO1 line (doesn't touch SPI during active TX)
            // Ignore DIO1 for the first 15 ms of transmission to prevent race conditions with stale pins
            if ((millis() - loraTxStartTime > 15) && (digitalRead(LORA_DIO1) == HIGH)) {
                SpiLock lock;
                prepareSpiMiso();
                
                lastTxState = radioModule.finishTransmit();
                loraTxActive = false;
                radioMode = 3; // RX
                
                // Put radio back in receive mode
                if (isMasterNode) {
                    radioModule.startReceive();
                } else {
                    if (slaveWaitingForResponse) {
                        radioModule.startReceive();
                    } else {
                        radioModule.startReceiveDutyCycle(LORA_RX_MS * 1000, LORA_SLEEP_MS * 1000);
                    }
                }
                
                restoreSpiMiso();
                if (lastTxState != RADIOLIB_ERR_NONE) {
                    if (isMasterNode) {
                        Serial.printf("[LoRa] Master response transmit failed, code: %d\n", lastTxState);
                    } else {
                        Serial.printf("[LoRa] Slave sync request transmit failed, code: %d\n", lastTxState);
                    }
                }
            } else if (millis() - loraTxStartTime > LORA_TX_TIMEOUT_MS) {
                // Timeout Guard: If transmission takes longer than timeout limit, force clear it
                SpiLock lock;
                prepareSpiMiso();
                
                lastTxState = RADIOLIB_ERR_TX_TIMEOUT;
                radioModule.finishTransmit();
                loraTxActive = false;
                radioMode = 3; // RX
                
                if (isMasterNode) {
                    radioModule.startReceive();
                } else {
                    if (slaveWaitingForResponse) {
                        radioModule.startReceive();
                    } else {
                        radioModule.startReceiveDutyCycle(LORA_RX_MS * 1000, LORA_SLEEP_MS * 1000);
                    }
                }
                
                restoreSpiMiso();
                if (isMasterNode) {
                    Serial.println("[LoRa] Master transmit TIMEOUT! Guard triggered.");
                } else {
                    Serial.println("[LoRa] Slave sync request transmit TIMEOUT! Guard triggered.");
                }
            }
        }
    }

    void waitForTxComplete() {
        uint32_t start = millis();
        // Wait up to block limit for active transmission to complete (via digitalRead)
        while (loraTxActive && (millis() - start < LORA_TX_BLOCK_MAX_MS)) {
            // Ignore DIO1 for the first 15 ms of transmission to prevent race conditions with stale pins
            if ((millis() - loraTxStartTime > 15) && (digitalRead(LORA_DIO1) == HIGH)) {
                SpiLock lock;
                prepareSpiMiso();
                radioModule.finishTransmit();
                loraTxActive = false;
                restoreSpiMiso();
                break;
            }
            delay(1);
        }
        // Force clear if we hit the limit
        if (loraTxActive) {
            SpiLock lock;
            prepareSpiMiso();
            radioModule.finishTransmit();
            loraTxActive = false;
            restoreSpiMiso();
        }
    }

    inline void prepareSpiMiso() {
        // Obsolete: LORA_MISO pin sharing is disabled
    }

    inline void restoreSpiMiso() {
        // Obsolete: LORA_MISO pin sharing is disabled
    }

    bool init(bool isMaster) {
        // Reclaim JTAG pins (GPIO 39-42) to behave as normal GPIOs
        esp_rom_gpio_pad_select_gpio(LORA_DIO1);
        esp_rom_gpio_pad_select_gpio(LORA_BUSY);
        esp_rom_gpio_pad_select_gpio(LORA_NSS);
        esp_rom_gpio_pad_select_gpio(LORA_RST);

        // Explicitly set pin modes for reclaimed GPIOs to enable input buffers and output drivers
        pinMode(LORA_DIO1, INPUT);
        pinMode(LORA_BUSY, INPUT);
        pinMode(LORA_NSS, OUTPUT);
        digitalWrite(LORA_NSS, HIGH);
        pinMode(LORA_RST, OUTPUT);
        digitalWrite(LORA_RST, HIGH);

        // 1. Hardware reset sequence (active-low reset)
        digitalWrite(LORA_RST, LOW);
        delay(10); // Hold reset LOW for 10ms
        digitalWrite(LORA_RST, HIGH);
        delay(20); // Wait 20ms for SX1262 to boot up

        // 2. Ensure NSS is driven HIGH (deselected) on startup
        pinMode(LORA_NSS, OUTPUT);
        digitalWrite(LORA_NSS, HIGH);
        
        delay(10); // Give the SX1262 a few milliseconds to start up after reset release

        // 3. Explicitly initialize SPI with our custom pins first so register check works
        SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);

        // Safe check hardware connection first (take <1ms and non-blocking)
        if (!checkHardwareConnection()) {
            Serial.println("[LoRa] Init aborted: Wio LoRa board not detected.");
            SpiLock lock;
            prepareSpiMiso();
            uint8_t val = radioMod->SPIreadRegister(0x08E7);
            restoreSpiMiso();
            if (val == 0xFF) {
                radioMode = -2; // SX1262 not present
            } else {
                radioMode = -1; // SX1262 SPI error
            }
            return false;
        }

        SpiLock lock;
        isMasterNode = isMaster;
        synchronized = isMaster; // Master is always "synchronized" with itself
        clockOffset = 0;
        lastSyncTime = millis();
        hasPendingPlay = false;

        // 1. Configure the physical RF switch gate if defined
        if (LORA_RF_SW != -1) {
            pinMode(LORA_RF_SW, OUTPUT);
            digitalWrite(LORA_RF_SW, HIGH);
        }

        // 2. Initialize the radio hardware using configuration settings from config.h
        // We set the TCXO reference voltage to 1.6V as required by the Wio shield.
        radioModule.setTCXO(1.6);
        int state = radioModule.begin(LORA_FREQUENCY, LORA_BANDWIDTH, LORA_SF, LORA_CR, LORA_SYNC_WORD, LORA_POWER, 8);
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] Init failed, code: %d\n", state);
            radioMode = -1; // SX1262 SPI error
            return false;
        }

        // Configure a 100 ms preamble to ensure receiver overlap during the sleep window
        state = radioModule.setPreambleLength(LORA_PREAMBLE_SYMBOLS);
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] setPreambleLength failed, code: %d\n", state);
            radioMode = -1;
            return false;
        }

        // 3. Configure the SX1262's internal DIO2 to drive the RF switch path automatically
        state = radioModule.setDio2AsRfSwitch(true);
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] DIO2 RF switch setup failed, code: %d\n", state);
            radioMode = -1;
            return false;
        }

        // 4. Put the radio in receive mode (continuous for master, duty-cycled for slave)
        if (isMasterNode) {
            state = radioModule.startReceive();
        } else {
            state = radioModule.startReceiveDutyCycle(LORA_RX_MS * 1000, LORA_SLEEP_MS * 1000);
        }
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] startReceive/DutyCycle failed, code: %d\n", state);
            radioMode = -1;
            return false;
        }

        radioMode = 3; // RX
        Serial.printf("[LoRa] Initialized successfully. Role: %s | Freq: %.1f MHz | BW: %.1f kHz | SF: %d | CR: %d | Sync: 0x%02X | Power: %d dBm | Preamble: %d syms\n",
                      isMaster ? "MASTER" : "SLAVE", LORA_FREQUENCY, LORA_BANDWIDTH, LORA_SF, LORA_CR, LORA_SYNC_WORD, LORA_POWER, LORA_PREAMBLE_SYMBOLS);
        loraInitialized = true;
        return true;
    }

    void update() {
        checkTxTimeout();

        // Master Node Logic
        if (isMasterNode) {
            // Listen for incoming client sync requests
            if (digitalRead(LORA_DIO1) == HIGH) {
                uint32_t t1 = millis(); // Record receipt time
                
                SpiLock lock;
                prepareSpiMiso();

                SyncPacket packet;
                int state = radioModule.readData((uint8_t*)&packet, sizeof(SyncPacket));
                if (state == RADIOLIB_ERR_NONE) {
                    triggerWioLoRaBlink();
                    if (packet.type == PacketType::SYNC_REQUEST) {
                        // Prepare the response packet
                        SyncPacket response;
                        response.type = PacketType::SYNC_RESPONSE;
                        response.seq = packet.seq;
                        response.t0 = packet.t0; // Echo slave's send time
                        response.t1 = t1;
                        response.t2 = millis();  // Record transmission start time

                        if (startNonBlockingTransmit((uint8_t*)&response, sizeof(SyncPacket))) {
                            Serial.printf("[LoRa] Received Slave sync request | Seq: %u | t0: %u. Sent response.\n", packet.seq, packet.t0);
                        }
                    } else {
                        // Re-enter receive mode if we didn't start a transmit response
                        if (!loraTxActive) {
                            radioModule.startReceive();
                        }
                    }
                } else {
                    // Reset to receive on read error
                    if (!loraTxActive) {
                        radioModule.startReceive();
                    }
                }

                restoreSpiMiso();
            }
        }
        // Slave Node Logic
        else {
            uint32_t now = millis();

            // 1. Periodically send a synchronization request (every 10 seconds to reduce traffic)
            if (now - lastRequestTime > 10000) {
                SpiLock lock;
                prepareSpiMiso();

                SyncPacket request;
                request.type = PacketType::SYNC_REQUEST;
                request.seq = ++requestSequence;
                request.t0 = now; // Client send time

                // Send request packet asynchronously (non-blocking)
                if (startNonBlockingTransmit((uint8_t*)&request, sizeof(SyncPacket))) {
                    lastRequestTime = now;
                    slaveWaitingForResponse = true;
                    Serial.printf("[LoRa] Slave sync request sent | Seq: %u | t0: %u | Status: IDLE --> ASYNC_QUEUED\n", request.seq, request.t0);
                }

                restoreSpiMiso();
            }

            // 2. Timeout for waiting for sync response (500 ms)
            if (slaveWaitingForResponse && (now - lastRequestTime > 500)) {
                SpiLock lock;
                prepareSpiMiso();
                
                slaveWaitingForResponse = false;
                radioModule.startReceiveDutyCycle(LORA_RX_MS * 1000, LORA_SLEEP_MS * 1000);
                
                restoreSpiMiso();
                Serial.println("[LoRa] Slave sync response timeout. Resuming duty-cycle sleep.");
            }

            // 3. Poll for the incoming response or playback triggers
            if (digitalRead(LORA_DIO1) == HIGH) {
                uint32_t t3 = millis(); // Record response receipt time

                SpiLock lock;
                prepareSpiMiso();

                SyncPacket packet;
                int state = radioModule.readData((uint8_t*)&packet, sizeof(SyncPacket));
                if (state == RADIOLIB_ERR_NONE) {
                    triggerWioLoRaBlink();

                    if (packet.type == PacketType::SYNC_RESPONSE) {
                        if (packet.seq == requestSequence) {
                            // NTP clock offset calculation
                            int32_t rtt = (int32_t)(t3 - packet.t0) - (int32_t)(packet.t2 - packet.t1);
                            int32_t latency = rtt / 2;
                            
                            // The master time at t3 was: packet.t2 + latency
                            int32_t currentOffset = (int32_t)(packet.t2 + latency) - (int32_t)t3;

                            if (!synchronized) {
                                clockOffset = currentOffset;
                                synchronized = true;
                                playSound("/lora_sync_ok.mp3");
                            } else {
                                // Exponential moving average filter to smooth offset measurements
                                clockOffset = (int32_t)(0.8f * clockOffset + 0.2f * currentOffset);
                            }
                            lastSyncTime = t3;
                            Serial.printf("[LoRa] Received Master sync response | Seq: %u | RTT: %d ms | Clock Offset: %d ms | t0: %u, t1: %u, t2: %u, t3: %u\n", packet.seq, rtt, clockOffset, packet.t0, packet.t1, packet.t2, t3);
                        } else {
                            Serial.printf("[LoRa] Warning: Received Master sync response with stale Seq: %u (expected: %u)\n", packet.seq, requestSequence);
                        }

                        // We received the response, stop waiting and resume duty cycle
                        if (slaveWaitingForResponse) {
                            slaveWaitingForResponse = false;
                            radioModule.startReceiveDutyCycle(LORA_RX_MS * 1000, LORA_SLEEP_MS * 1000);
                        }
                    } 
                    else if (packet.type == PacketType::PLAY_TRIGGER) {
                        // Playback trigger received from master
                        strncpy(pendingPlayFile, packet.filename, sizeof(pendingPlayFile) - 1);
                        pendingPlayMasterTime = packet.playTime;
                        hasPendingPlay = true;
                        
                        // Extract target spatial configuration for this Node
                        int node_idx = NODE_ID;
                        if (node_idx >= 0 && node_idx < 5) {
                            activeDqsDegrees = packet.nodeConfigs[node_idx].dqs_degrees;
                            activeDfsFreqMh = packet.nodeConfigs[node_idx].dfs_freq_mH;
                            Serial.printf("[LoRa] Applied spatial config for Node ID %d: DQS=%d deg, DFS=%d mH\n", 
                                          node_idx, activeDqsDegrees, activeDfsFreqMh);
                        }
                        
                        Serial.printf("[LoRa] Play trigger received: %s at master time: %u\n", 
                                      pendingPlayFile, pendingPlayMasterTime);
                    }
                    else if (packet.type == PacketType::NODE_A_DATA) {
                        NodeADataPacket* dataPacket = (NodeADataPacket*)&packet;
                        
                        // Temporarily disabled: pot1 controls DQS/Hilbert parameters, not volume gain.
                        /*
                        float y = (float)dataPacket->pot1 / 255.0f;
                        float gain = 0.0f;
                        const float mute_threshold = 0.05f;
                        if (y >= mute_threshold) {
                            float z = (y - mute_threshold) / (1.0f - mute_threshold);
                            z = constrain(z, 0.0f, 1.0f);
                            gain = VOLUME_LOG_MIN * powf(VOLUME_LOG_MAX / VOLUME_LOG_MIN, z);
                            gain = constrain(gain, VOLUME_LOG_MIN, VOLUME_LOG_MAX);
                        }
                        
                        setTargetVolume_log(gain);
                        if (out) {
                            out->SetVolumeGain(gain);
                        }
                        */
                        Serial.printf("[LoRa] Received Master Pot1 update (DQS/DFS routing active): %d\n", dataPacket->pot1);
                    }
                } else {
                    Serial.printf("[LoRa] Slave readData failed, code: %d\n", state);
                }
                
                if (!loraTxActive) {
                    // Re-enter receive mode (continuous if waiting for response, duty-cycled otherwise)
                    if (slaveWaitingForResponse) {
                        radioModule.startReceive();
                    } else {
                        radioModule.startReceiveDutyCycle(LORA_RX_MS * 1000, LORA_SLEEP_MS * 1000);
                    }
                }

                restoreSpiMiso();
            }
        }
    }

    uint32_t getMasterTime() {
        if (isMasterNode) {
            return millis();
        }
        return millis() + clockOffset;
    }

    bool isSynced() {
        if (isMasterNode) return true;
        // Mark out of sync if we haven't received a reply in 10 seconds
        if (millis() - lastSyncTime > 10000) {
            synchronized = false;
        }
        return synchronized;
    }

    int32_t getClockOffset() {
        return clockOffset;
    }

    uint32_t getTimeSinceLastSyncMs() {
        if (isMasterNode) return 0;
        if (!synchronized) return 999999;
        return millis() - lastSyncTime;
    }

    void broadcastPlayTrigger(const char* filename, uint32_t delayMs, const NodeConfig* nodeConfigs) {
        if (!isMasterNode) return;

        // Wait for any active sensor broadcast to finish
        waitForTxComplete();

        uint32_t targetMasterTime = getMasterTime() + delayMs;

        SyncPacket trigger;
        trigger.type = PacketType::PLAY_TRIGGER;
        trigger.seq = 0;
        trigger.playTime = targetMasterTime;
        strncpy(trigger.filename, filename, sizeof(trigger.filename) - 1);

        // Copy the configurations into the trigger payload
        if (nodeConfigs) {
            memcpy(trigger.nodeConfigs, nodeConfigs, sizeof(trigger.nodeConfigs));
        } else {
            memset(trigger.nodeConfigs, 0, sizeof(trigger.nodeConfigs));
        }

        // Broadcast to all nodes asynchronously
        startNonBlockingTransmit((uint8_t*)&trigger, sizeof(SyncPacket));

        // Also schedule locally (using local Master config)
        if (nodeConfigs) {
            activeDqsDegrees = nodeConfigs[NODE_ID].dqs_degrees;
            activeDfsFreqMh = nodeConfigs[NODE_ID].dfs_freq_mH;
            Serial.printf("[LoRa] Master applied local config: DQS=%d deg, DFS=%d mH\n", 
                          activeDqsDegrees, activeDfsFreqMh);
        } else {
            activeDqsDegrees = 0;
            activeDfsFreqMh = 0;
        }

        strncpy(pendingPlayFile, filename, sizeof(pendingPlayFile) - 1);
        pendingPlayMasterTime = targetMasterTime;
        hasPendingPlay = true;

        Serial.printf("[LoRa] Master broadcasted play trigger: %s at time: %u (Slave: %u, Delay: %u ms)\n", 
                      filename, targetMasterTime, trigger.playTime, delayMs);
    }

    bool checkHardwareConnection() {
        if (loraInitialized) {
            return true;
        }
        if (loraTxActive) {
            return true;
        }

        SpiLock lock;
        prepareSpiMiso();

        // Read OCP Configuration register (0x08E7)
        uint8_t val = radioMod->SPIreadRegister(0x08E7);

        restoreSpiMiso();

        // Returns true if register value is valid (neither 0x00 nor 0xFF)
        return (val != 0x00 && val != 0xFF);
    }

    bool checkPlayTrigger(char* filenameOut, uint32_t& triggerTimeOut) {
        if (hasPendingPlay) {
            if (!isSynced()) {
                hasPendingPlay = false;
                return false;
            }
            strncpy(filenameOut, pendingPlayFile, 31);
            filenameOut[31] = '\0';
            
            // Translate master target time to local millis() time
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

    void sendNodeAData(uint8_t buttonState) {
        static uint32_t seqNum = 0;
        static uint8_t lastSentPot1 = 0;
        static uint8_t lastSentPot2 = 0;
        static uint8_t lastSentButton = 255; // Force initial send
        static unsigned long lastSentTime = 0;

        uint8_t curPot1 = readPot1_uint8();
        uint8_t curPot2 = readPot2_uint8();

        bool change = (abs((int)curPot1 - (int)lastSentPot1) >= 3) ||
                      (abs((int)curPot2 - (int)lastSentPot2) >= 3) ||
                      (buttonState != lastSentButton);

        bool heartbeat = (millis() - lastSentTime >= 5000);

        if (!change && !heartbeat) {
            return; // Skip transmission if no change and heartbeat hasn't expired
        }

        if (loraTxActive) {
            // Print debug status showing BUSY --> BUSY_SKIPPED without touching SPI
            Serial.printf("[LoRa] NODE_A send | Seq: %u | Pot1: %u | Pot2: %u | Button: %d | MasterTime: %u | Status: BUSY --> BUSY_SKIPPED\n",
                          seqNum++, 
                          curPot1, 
                          curPot2, 
                          buttonState, 
                          getMasterTime()
                        );
            return;
        }

        // 1. Verify if the LoRa hardware is physically present
        bool hardwareOk = checkHardwareConnection();
        
        if (!hardwareOk) {
            static unsigned long lastWarn = 0;
            if (millis() - lastWarn > 5000) {
                lastWarn = millis();
                Serial.println("[LoRa] Wio LoRa Board not detected (SPI down). Skipping transmission.");
            }
            lastTxState = RADIOLIB_ERR_NONE; // Clear to prevent useless init attempts if board is missing
            
            // Print debug status showing NO_BOARD --> NO_BOARD
            Serial.printf("[LoRa] NODE_A send | Seq: --- | Pot1: %u | Pot2: %u | Button: %d | MasterTime: %u | Status: NO_BOARD --> NO_BOARD\n",
                          curPot1, 
                          curPot2, 
                          buttonState, 
                          getMasterTime()
                        );
            return;
        }

        // 2. If previous Tx failed, try to re-initialize the radio
        if (lastTxState != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] Previous transmit failed (code: %d). Re-initializing LoRa module...\n", lastTxState);
            if (init(true)) {
                Serial.println("[LoRa] Re-initialization successful!");
            } else {
                Serial.println("[LoRa] Re-initialization failed!");
            }
        }

        // MASTER NODE: Retrieve values from button, pot1, pot2 and send as LORA package.
        NodeADataPacket packet;
        packet.type = PacketType::NODE_A_DATA;
        packet.seq = seqNum++;
        packet.timestamp = getMasterTime();
        packet.pot1 = curPot1;
        packet.pot2 = curPot2;
        packet.buttonState = buttonState;

        // Send over LoRa asynchronously
        bool success = startNonBlockingTransmit((uint8_t*)&packet, sizeof(NodeADataPacket));
        if (success) {
            lastSentPot1 = curPot1;
            lastSentPot2 = curPot2;
            lastSentButton = buttonState;
            lastSentTime = millis();
        } else if (!loraTxActive) {
            lastTxState = RADIOLIB_ERR_TX_TIMEOUT;
        }

        // Print debug status showing IDLE --> ASYNC_QUEUED or IDLE --> TX_FAILED
        Serial.printf("[LoRa] NODE_A send | Seq: %u | Pot1: %u | Pot2: %u | Button: %d | MasterTime: %u | Status: IDLE --> %s\n",
                      packet.seq, 
                      packet.pot1, 
                      packet.pot2, 
                      buttonState, 
                      packet.timestamp,
                      success ? "ASYNC_QUEUED" : "TX_FAILED"
                    );
    }

    void sleep() {
        if (loraInitialized) {
            SpiLock lock;
            prepareSpiMiso();
            radioModule.sleep();
            restoreSpiMiso();
            radioMode = 4; // SLEEP
        }
    }

} // namespace TimeSyncLoRa
