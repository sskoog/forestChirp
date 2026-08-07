#include "time_sync_lora.h"
#include "config.h"
#include "adc.h"
#include "leds_buttons.h"
#include "audio_output.h"
#include "file_storage.h"
#include <RadioLib.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>

volatile int loraSpiActiveCount = 0;
#if (DISABLE_SD_CARD == 0)
SemaphoreHandle_t spiMutex = nullptr;
#endif

volatile int16_t activeDqsDegrees = 0;
volatile int16_t activeDfsFreq_mHz = 0;

struct SpiLock {
    SpiLock() {
        loraSpiActiveCount++;
        #if (DISABLE_SD_CARD == 0)
        if (spiMutex != nullptr) {
            xSemaphoreTake(spiMutex, portMAX_DELAY);
        }
        #endif
    }
    ~SpiLock() {
        #if (DISABLE_SD_CARD == 0)
        if (spiMutex != nullptr) {
            xSemaphoreGive(spiMutex);
        }
        #endif
        loraSpiActiveCount--;
    }
};

#include "audio_utils.h"

namespace TimeSyncLoRa {

    void NodeConfig::setVolume(float vol) {
        volume_gain = (uint8_t)constrain(roundf((vol / VOLUME_LOG_MAX) * 255.0f), 0, 255);
    }

    float NodeConfig::getVolume() const {
        return (volume_gain / 255.0f) * VOLUME_LOG_MAX;
    }

    void NodeConfig::setDqsDegrees(int16_t deg) {
        dqs_phase = (uint8_t)constrain(roundf((deg / 360.0f) * 255.0f), 0, 255);
    }

    int16_t NodeConfig::getDqsDegrees() const {
        return (int16_t)roundf((dqs_phase / 255.0f) * 360.0f);
    }

    void NodeConfig::setDfsFreqMhz(int16_t mHz) {
        dfs_freq = (uint8_t)constrain(mHz / 8, 0, 255);
    }

    int16_t NodeConfig::getDfsFreqMhz() const {
        return (int16_t)dfs_freq * 8;
    }

    volatile int radioMode = 0;
    volatile bool pendingSyncOkSound = false;
    volatile bool pendingRadioFailedSleep = false;
    static volatile uint32_t bootTimeMs = 0;
    static volatile bool pendingHeartbeat = false;
    static volatile uint64_t heartbeatTxTimeUs = 0;
    static volatile bool hasAchievedInitialSync = false;

    // SlaveTracker vars: nodeId, online, lastSeenTimestamp, lastSentTimestamp, NodeConfig config, vBat, isPlaying, busyUntilMs
    SlaveTracker slaveTrackers[4] = {
        {1, false, 0, 0, {255, 0, 0, 0}, 0, false, 0}, // Node B (Slave 1)
        {2, false, 0, 0, {255, 0, 0, 0}, 0, false, 0}, // Node C (Slave 2)
        {3, false, 0, 0, {255, 0, 0, 0}, 0, false, 0}, // Node D (Slave 3)
        {4, false, 0, 0, {255, 0, 0, 0}, 0, false, 0}  // Node E (Slave 4)
    };
    static uint32_t masterBusyUntilMs = 0;

    volatile SystemState systemState = SystemState::STANDBY;
    static uint32_t lastStandbyActivityTime = 0;
    static uint32_t lastMasterInteractionTime = 0;

    static volatile uint64_t lastDio1Micros = 0;
    static volatile bool dio1Fired = false;
    static volatile int64_t clockOffsetUs = 0;
    static volatile uint32_t lastBeaconMs = 0;
    static volatile uint16_t beaconSequence = 0;

    void IRAM_ATTR loraInterruptHandler() {
        lastDio1Micros = esp_timer_get_time();
        dio1Fired = true;
    }

    // Radio instance using custom pins mapped in config.h
    // NSS: LORA_NSS (D3 / GPIO4)
    // DIO1: LORA_DIO1 (D0 / GPIO1)
    // RST: LORA_RST (D2 / GPIO3)
    // BUSY: LORA_BUSY (D1 / GPIO2)
    static Module* radioMod = new Module(LORA_NSS, LORA_DIO1, LORA_RST, LORA_BUSY);
    static SX1262 radioModule = radioMod;
    // Module internal state variables
    static volatile bool isMasterNode = false;
    static volatile bool synchronized = false;
    static volatile int32_t clockOffset = 0; // masterTime = localTime + clockOffset
    static volatile uint32_t lastSyncTime = 0;
    static volatile uint32_t lastRequestTime = 0;
    static volatile uint32_t requestSequence = 0;
    static volatile bool slaveWaitingForResponse = false;
    static volatile bool loraInitialized = false;
    static volatile uint32_t consecutiveFailedRequests = 0;
    static volatile uint32_t currentSyncInterval = 3000;

    // Trigger state variables
    static char pendingPlayFile[32] = {0};
    static volatile uint32_t pendingPlayMasterTime = 0;
    static volatile bool hasPendingPlay = false;


    static bool loraTxActive = false;
    static int lastTxState = RADIOLIB_ERR_NONE;
    static uint32_t loraTxStartTime = 0;

    bool startNonBlockingTransmit(uint8_t* data, size_t len) {
        if (loraTxActive) {
            return false;
        }
        
        SpiLock lock;
        
        // Use blocking transmit to guarantee high reliability and bypass non-blocking driver anomalies
        int state = radioModule.transmit(data, len);
        
        if (state == RADIOLIB_ERR_NONE) {
            lastTxState = RADIOLIB_ERR_NONE;
            if (isMasterNode || slaveWaitingForResponse) {
                radioModule.startReceive();
            } else {
                setSystemState(systemState, true);
            }
            return true;
        } else {
            lastTxState = state;
            return false;
        }
    }

    void checkTxTimeout() {
        if (loraTxActive) {

            // Simple non-blocking check on physical DIO1 line (doesn't touch SPI during active TX)
            // Ignore DIO1 for the first 15 ms of transmission to prevent race conditions with stale pins
            if ((millis() - loraTxStartTime > 15) && (digitalRead(LORA_DIO1) == HIGH)) {
                SpiLock lock;
                
                lastTxState = radioModule.finishTransmit();
                loraTxActive = false;
                radioMode = 3; // RX
                
                if (isMasterNode || slaveWaitingForResponse) {
                    radioModule.startReceive();
                } else {
                    setSystemState(systemState, true);
                }
                if (lastTxState != RADIOLIB_ERR_NONE) {
                    if (isMasterNode) {
                        Serial.printf("[LoRa] Master response transmit failed, code: %d\n", lastTxState);
                    } else {
                        Serial.printf("[LoRa] Slave sync request transmit failed, code: %d\n", lastTxState);
                    }
                }
            } else if (millis() - loraTxStartTime > LORA_TX_TIMEOUT_MS) {
                SpiLock lock;
                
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
                        if (systemState == SystemState::IDLE) {
                            radioModule.startReceiveDutyCycle(LORA_IDLE_RX_MS * 1000, LORA_IDLE_SLEEP_MS * 1000);
                        } else {
                            radioModule.startReceive();
                        }
                    }
                }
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
                radioModule.finishTransmit();
                loraTxActive = false;
                break;
            }
            vTaskDelay(1);
        }
        // Force clear if we hit the limit
        if (loraTxActive) {
            SpiLock lock;
            radioModule.finishTransmit();
            loraTxActive = false;
        }
    }

    

    

    const char* systemStateToString(SystemState state) {
        switch (state) {
            case SystemState::IDLE:    return "IDLE";
            case SystemState::STANDBY: return "STANDBY";
            case SystemState::PLAY:    return "PLAY";
            default:                   return "UNKNOWN";
        }
    }

    void setSystemState(SystemState state, bool force) {
        if (isMasterNode && state == SystemState::IDLE) {
            state = SystemState::STANDBY;
        }
        if (systemState == state && !force) return;

        SystemState oldState = systemState;
        systemState = state;
        Serial.printf("[State] Transition: %s --> %s\n", 
                      systemStateToString(oldState), 
                      systemStateToString(state));

        uint32_t targetFreq = CPU_FCK_HIGH;
        if (state == SystemState::IDLE) {
            targetFreq = CPU_FCK_LOW;
        } else if (state == SystemState::STANDBY) {
            targetFreq = CPU_FCK_MED;
        }
        setCPUfreq(targetFreq);

        if (!loraInitialized) return;

        SpiLock lock;

        if (state == SystemState::IDLE) {
            if (isMasterNode) {
                radioModule.startReceive();
            } else {
                radioModule.setPreambleLength(LORA_IDLE_PREAMBLE_SYMS);
                radioModule.startReceiveDutyCycle(LORA_IDLE_RX_MS * 1000, LORA_IDLE_SLEEP_MS * 1000);
            }
            radioMode = 3;
        } 
        else if (state == SystemState::STANDBY) {
            radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
            radioModule.startReceive(); // Continuous receive for both Master and Slaves in STANDBY
            radioMode = 3;
            lastStandbyActivityTime = millis();
        } 
        else if (state == SystemState::PLAY) {
            lastStandbyActivityTime = millis();
            radioModule.startReceive(); // Continuous receive for immediate trigger checks during playback
        }
    }

    bool init(bool isMaster) {
        #if (DISABLE_SD_CARD == 0)
        if (spiMutex == nullptr) {
            spiMutex = xSemaphoreCreateMutex();
        }
        #endif

        Serial.printf("[LoRa] Packet sizes | Beacon: %d, PlayTrigger: %d\n", 
                      (int)sizeof(SyncBeaconPacket), (int)sizeof(PlayTriggerPacket));

        uint32_t bootFreq = CPU_FCK_MED; // Boot into Standby clock (80 MHz)
        if (getCpuFrequencyMhz() != bootFreq) {
            setCpuFrequencyMhz(bootFreq);
            Serial.printf("[Power] Initialized CPU clock at %d MHz\n", bootFreq);
        }

        pinMode(LORA_DIO1, INPUT);
        pinMode(LORA_BUSY, INPUT);
        pinMode(LORA_NSS, OUTPUT);
        digitalWrite(LORA_NSS, HIGH);
        pinMode(LORA_RST, OUTPUT);
        digitalWrite(LORA_RST, HIGH);

        // Reclaim JTAG pins (GPIO 39-42) to behave as normal GPIOs
        // Must be done AFTER pinMode/attachInterrupt calls to override JTAG defaults
        esp_rom_gpio_pad_select_gpio(LORA_DIO1);
        esp_rom_gpio_pad_select_gpio(LORA_BUSY);
        esp_rom_gpio_pad_select_gpio(LORA_NSS);
        esp_rom_gpio_pad_select_gpio(LORA_RST);

        // 1. Hardware reset sequence (active-low reset)
        digitalWrite(LORA_RST, LOW);
        vTaskDelay(pdMS_TO_TICKS(10)); // Hold reset LOW for 10ms
        digitalWrite(LORA_RST, HIGH);
        vTaskDelay(pdMS_TO_TICKS(20)); // Wait 20ms for SX1262 to boot up

        // 2. Ensure NSS is driven HIGH (deselected) on startup
        pinMode(LORA_NSS, OUTPUT);
        digitalWrite(LORA_NSS, HIGH);
        
        vTaskDelay(pdMS_TO_TICKS(10)); // Give the SX1262 a few milliseconds to start up after reset release

        // 3. Explicitly initialize SPI with our custom pins first so register check works
        SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);

        // Safe check hardware connection first (take <1ms and non-blocking)
        if (!checkHardwareConnection()) {
            Serial.println("[LoRa] Init aborted: Wio LoRa board not detected.");
            SpiLock lock;
            uint8_t val = radioMod->SPIreadRegister(0x08E7);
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
        clockOffsetUs = 0;
        lastSyncTime = millis();
        hasPendingPlay = false;
        lastBeaconMs = millis() - 10000; // Trigger beacon shortly after startup
        beaconSequence = 0;
        dio1Fired = false;
        lastDio1Micros = 0;
        bootTimeMs = millis();
        pendingRadioFailedSleep = false;
        pendingHeartbeat = false;
        hasAchievedInitialSync = false;

        // Initialize state machine tracker states
        systemState = SystemState::STANDBY;
        lastStandbyActivityTime = millis();
        lastMasterInteractionTime = millis();

        // 1. Configure the physical RF switch gate if defined
        if (LORA_RF_SW != -1) {
            pinMode(LORA_RF_SW, OUTPUT);
            digitalWrite(LORA_RF_SW, HIGH);
        }

        // 2. Initialize the radio hardware using configuration settings from config.h
        // We set the TCXO reference voltage to 1.6V as required by the Wio shield, and 2 ms stabilization delay
        radioModule.setTCXO(1.6, 128);
        int state = radioModule.begin(LORA_FREQUENCY, LORA_BANDWIDTH, LORA_SF, LORA_CR, LORA_SYNC_WORD, LORA_POWER, 8);
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] Radio initialization failed, code: %d\n", state);
            radioMode = -1; // SX1262 SPI error
            return false;
        }

        // Attach DIO1 interrupt to capture packet timestamps in microsecond domain
        attachInterrupt(digitalPinToInterrupt(LORA_DIO1), loraInterruptHandler, RISING);

        // Configure short standby preamble
        state = radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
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

        // 4. Put the radio in receive mode (initial state configuration)
        setSystemState(systemState, true);

        radioMode = 3; // RX
        Serial.printf("[LoRa] Initialized successfully. Role: %s | Freq: %.1f MHz | BW: %.1f kHz | SF: %d | CR: %d | Sync: 0x%02X | Power: %d dBm | Preamble: %d syms\n",
                      isMaster ? "MASTER" : "SLAVE", LORA_FREQUENCY, LORA_BANDWIDTH, LORA_SF, LORA_CR, LORA_SYNC_WORD, LORA_POWER, LORA_STANDBY_PREAMBLE_SYMS);
        loraInitialized = true;

        if (isMasterNode) {
            Serial.println("[LoRa] Master Node booted/reset. Broadcasting startup WAKE_UP to all nodes (3 times)...");
            for (int r = 0; r < 3; r++) {
                SpiLock lock;
                radioModule.setPreambleLength(LORA_IDLE_PREAMBLE_SYMS);
                WakeUpPacket wakeUp;
                wakeUp.type = PacketType::WAKE_UP;
                wakeUp.target_node_id = 0xFF; // Broadcast to all
                int warm_state = radioModule.transmit((uint8_t*)&wakeUp, sizeof(WakeUpPacket));
                if (warm_state == RADIOLIB_ERR_NONE) {
                    Serial.printf("[LoRa] Startup WAKE_UP packet broadcast %d complete.\n", r + 1);
                } else {
                    Serial.printf("[LoRa] Startup WAKE_UP broadcast %d failed, code: %d\n", r + 1, warm_state);
                }
                radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
                if (r < 2) {
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
            }
            // Let's also transmit a SYNC_BEACON immediately so they can synchronize right away
            vTaskDelay(pdMS_TO_TICKS(50));
            broadcastSyncBeacon();
            radioModule.startReceive();
        } else {
            // Slaves enter receive mode continuously to lock on the first beacon
            radioModule.startReceive();
        }

        return true;
    }

    void update() {
        if (radioMode == 0) return;

        uint32_t now = millis();

        // Master Node Logic
        if (isMasterNode) {
            // Broadcast beacon every 10 seconds
            if (now - lastBeaconMs >= 10000) {
                // Before sending the new beacon, check which slaves responded to the previous beacon
                for (int i = 0; i < 4; i++) {
                    if (slaveTrackers[i].online) {
                        if (slaveTrackers[i].lastSeenTimestamp < lastBeaconMs) {
                            slaveTrackers[i].online = false;
                            Serial.printf("[LoRa] Slave %c missed heartbeat. Marked OFFLINE.\n", 'B' + i);
                        }
                    }
                }
                broadcastSyncBeacon();
            }

            // Master still polls for incoming packets (TDMA heartbeats)
            if (dio1Fired) {
                dio1Fired = false;
                SpiLock lock;
                size_t len = radioModule.getPacketLength();
                if (len > 0 && len <= 64) {
                    uint8_t rxBuf[64] = {0};
                    int state = radioModule.readData(rxBuf, len);
                    if (state == RADIOLIB_ERR_NONE) {
                        PacketType type = (PacketType)rxBuf[0];
                        if (type == PacketType::SYNC_REQUEST && len >= sizeof(SyncRequestPacket)) {
                            SyncRequestPacket* req = (SyncRequestPacket*)rxBuf;
                            if (req->node_id >= 1 && req->node_id <= 4) {
                                int trackerIdx = req->node_id - 1;
                                slaveTrackers[trackerIdx].online = true;
                                slaveTrackers[trackerIdx].lastSeenTimestamp = millis();
                                slaveTrackers[trackerIdx].vBat = req->vBat;
                                triggerWioLoRaBlink();
                                Serial.printf("[LoRa] Master tracked Slave %c ONLINE | vBat: %.1fV\n", 
                                              'A' + req->node_id, (float)req->vBat / 10.0f);
                            }
                        }
                    }
                }
                radioModule.startReceive();
            }
        }
        // Slave Node Logic
        else {
            // Handle boot timeout if not yet synchronized (keep awake for 60 seconds, only on initial boot/wake)
            static bool radioFailedPlayed = false;
            if (!hasAchievedInitialSync && !pendingRadioFailedSleep && !radioFailedPlayed) {
                if (now - bootTimeMs > 60000) {
                    Serial.println("[LoRa] Slave failed to sync within 60 seconds of boot/wake. Playing 'radio_failed.mp3' and entering low-power mode...");
                    playSound("radio_failed.mp3");
                    pendingRadioFailedSleep = true;
                    radioFailedPlayed = true;
                }
            }

            // Check and send scheduled TDMA Heartbeat response
            if (pendingHeartbeat && (esp_timer_get_time() >= heartbeatTxTimeUs)) {
                pendingHeartbeat = false;

                SyncRequestPacket response;
                response.type = PacketType::SYNC_REQUEST;
                response.node_id = NODE_ID;
                response.vBat = (uint8_t)constrain(roundf(getVbat() * 10.0f), 0, 255);
                response.seq = ++beaconSequence;
                response.t0 = millis();

                SpiLock lock;
                radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
                int state = radioModule.transmit((uint8_t*)&response, sizeof(SyncRequestPacket));
                if (state == RADIOLIB_ERR_NONE) {
                    Serial.printf("[LoRa] Sent TDMA Heartbeat slot %d | vBat: %.1fV\n", NODE_ID, getVbat());
                } else {
                    Serial.printf("[LoRa] Failed to send TDMA Heartbeat, code: %d\n", state);
                }

                // Return to appropriate RX mode based on systemState
                if (systemState == SystemState::IDLE) {
                    radioModule.setPreambleLength(LORA_IDLE_PREAMBLE_SYMS);
                    radioModule.startReceiveDutyCycle(LORA_IDLE_RX_MS * 1000, LORA_IDLE_SLEEP_MS * 1000);
                } else {
                    radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
                    radioModule.startReceive();
                }
            }

            // Handle standby inactivity timeout
            if (systemState == SystemState::STANDBY) {
                if (now - lastStandbyActivityTime > LORA_STANDBY_TIMEOUT_MS) {
                    setSystemState(SystemState::IDLE);
                }
            }

            // Check if dio1 interrupt fired (packet received)
            if (dio1Fired) {
                dio1Fired = false;
                uint64_t rxTimeUs = lastDio1Micros;

                SpiLock lock;
                size_t len = radioModule.getPacketLength();
                if (len > 0 && len <= 64) {
                    uint8_t rxBuf[64] = {0};
                    int state = radioModule.readData(rxBuf, len);
                    if (state == RADIOLIB_ERR_NONE) {
                        triggerWioLoRaBlink();
                        PacketType type = (PacketType)rxBuf[0];
                        
                        if (type == PacketType::PLAY_TRIGGER || type == PacketType::WAKE_UP) {
                            lastStandbyActivityTime = now;
                        }

                        if (systemState == SystemState::IDLE) {
                            if (type == PacketType::PLAY_TRIGGER || type == PacketType::WAKE_UP) {
                                setSystemState(SystemState::STANDBY);
                            }
                        }

                        if (type == PacketType::SYNC_BEACON && len >= sizeof(SyncBeaconPacket)) {
                            SyncBeaconPacket* beacon = (SyncBeaconPacket*)rxBuf;
                            uint32_t toaUs = radioModule.getTimeOnAir(sizeof(SyncBeaconPacket));
                            
                            // True master time when packet finished receiving
                            uint64_t masterRxTimeUs = beacon->t_master + toaUs;
                            
                            // offset = masterTime - localTime
                            int64_t currentOffsetUs = (int64_t)masterRxTimeUs - (int64_t)rxTimeUs;
                            
                            consecutiveFailedRequests = 0;
                            lastSyncTime = now;

                            if (!synchronized) {
                                clockOffsetUs = currentOffsetUs;
                                clockOffset = (int32_t)(clockOffsetUs / 1000);
                                synchronized = true;
                                if (!hasAchievedInitialSync) {
                                    hasAchievedInitialSync = true;
                                    pendingSyncOkSound = true;
                                }
                                Serial.printf("[LoRa] Initial sync achieved | Offset: %lld us (%d ms) | ToA: %u us\n", 
                                              clockOffsetUs, clockOffset, toaUs);
                            } else {
                                int64_t diff = currentOffsetUs - clockOffsetUs;
                                if (diff < 0) diff = -diff;
                                if (diff > 100000) { // 100 ms discontinuity
                                    Serial.printf("[LoRa] WARNING: Clock offset discontinuity detected (%lld us). Snapping clock offset.\n", diff);
                                    clockOffsetUs = currentOffsetUs;
                                } else {
                                    // Smooth filtering: 80% old + 20% new
                                    clockOffsetUs = (int64_t)(0.8f * clockOffsetUs + 0.2f * currentOffsetUs);
                                }
                                clockOffset = (int32_t)(clockOffsetUs / 1000);
                            }

                            // Schedule TDMA Heartbeat response
                            heartbeatTxTimeUs = rxTimeUs + NODE_ID * 100000ULL;
                            pendingHeartbeat = true;

                            // Dynamic volume update from the Master during active playback
                            float masterVol = (float)beacon->volume_gain / 255.0f;
                            // Check if volume changed (with small tolerance for rounding)
                            if (abs(getTargetVolume_log() - masterVol) > 0.002f) {
                                Serial.printf("[LoRa] Dynamic volume update from Master: %.3f\n", masterVol);
                                setTargetVolume_log(masterVol);
                            }

                            // Dynamic DSP Mode update from the Master
                            if (currentDspMode != beacon->dsp_mode) {
                                Serial.printf("[LoRa] Dynamic DSP Mode update from Master: %d (was %d)\n", 
                                              beacon->dsp_mode, currentDspMode);
                                currentDspMode = beacon->dsp_mode;
                            }
                        }
                        else if (type == PacketType::WAKE_UP && len >= sizeof(WakeUpPacket)) {
                            WakeUpPacket* wake = (WakeUpPacket*)rxBuf;
                            if (wake->target_node_id == 0xFF || wake->target_node_id == NODE_ID) {
                                Serial.printf("[LoRa] Received Wake-Up packet targeted at Node: %d. Transitioning to STANDBY.\n", wake->target_node_id);
                                setSystemState(SystemState::STANDBY);
                            } else {
                                Serial.printf("[LoRa] Ignored Wake-Up packet targeted at Node: %d (this is Node: %d)\n", wake->target_node_id, NODE_ID);
                            }
                        }
                        else if (type == PacketType::PLAY_TRIGGER && len >= sizeof(PlayTriggerPacket)) {
                            PlayTriggerPacket* trigger = (PlayTriggerPacket*)rxBuf;
                            // Check if the trigger is broadcast or targets this node directly
                            if (trigger->target_node_id == 0xFF || trigger->target_node_id == NODE_ID) {
                                static uint32_t lastReceivedPlayTime = 0;
                                if (trigger->playTime != lastReceivedPlayTime) {
                                    lastReceivedPlayTime = trigger->playTime;
                                    
                                    int node_idx = NODE_ID;
                                    int trigger_idx = node_idx - 1;

                                     if (strcmp(trigger->filename, "none") == 0 || 
                                         strcmp(trigger->filename, "/none") == 0 || 
                                         trigger->filename[0] == '\0' || 
                                         strcmp(trigger->filename, "/") == 0) {
                                        if (node_idx >= 1 && node_idx < 5) {
                                            setTargetVolume_log(trigger->nodeConfigs[trigger_idx].getVolume());
                                            activeDqsDegrees = trigger->nodeConfigs[trigger_idx].getDqsDegrees();
                                            activeDfsFreq_mHz = trigger->nodeConfigs[trigger_idx].getDfsFreqMhz();
                                            currentDspMode = trigger->nodeConfigs[trigger_idx].dsp_mode;
                                            Serial.printf("[LoRa] Applied immediate config for targeted Node %d (no playback): Vol=%.3f, DQS=%d deg, DFS=%d mHz, DSP Mode=%d\n", 
                                                          node_idx, trigger->nodeConfigs[trigger_idx].getVolume(), activeDqsDegrees, activeDfsFreq_mHz, currentDspMode);
                                        }
                                        stopAudioStreams();
                                    } else {
                                        stopAudioStreams();
                                        strncpy(pendingPlayFile, trigger->filename, sizeof(pendingPlayFile) - 1);
                                        pendingPlayMasterTime = trigger->playTime;
                                        hasPendingPlay = true;
                                        
                                        if (node_idx >= 1 && node_idx < 5) {
                                            setTargetVolume_log(trigger->nodeConfigs[trigger_idx].getVolume());
                                            activeDqsDegrees = trigger->nodeConfigs[trigger_idx].getDqsDegrees();
                                            activeDfsFreq_mHz = trigger->nodeConfigs[trigger_idx].getDfsFreqMhz();
                                            currentDspMode = trigger->nodeConfigs[trigger_idx].dsp_mode;
                                            Serial.printf("[LoRa] Applied config for targeted Node %d: Vol=%.3f, DQS=%d deg, DFS=%d mHz, DSP Mode=%d\n", 
                                                          node_idx, trigger->nodeConfigs[trigger_idx].getVolume(), activeDqsDegrees, activeDfsFreq_mHz, currentDspMode);
                                        }
                                        Serial.printf("[LoRa] Play trigger received: %s at master time: %u\n", 
                                                      pendingPlayFile, pendingPlayMasterTime);
                                    }
                                } else {
                                    Serial.printf("[LoRa] Ignored duplicate play trigger for time: %u\n", trigger->playTime);
                                }
                            } else {
                                Serial.printf("[LoRa] Ignored play trigger targeted at Node: %d (this is Node: %d)\n", trigger->target_node_id, NODE_ID);
                            }
                        }
                    } else {
                        Serial.printf("[LoRa] Slave readData failed, code: %d\n", state);
                    }
                }
                
                // Return to appropriate RX mode based on systemState
                if (systemState == SystemState::IDLE) {
                    radioModule.setPreambleLength(LORA_IDLE_PREAMBLE_SYMS);
                    radioModule.startReceiveDutyCycle(LORA_IDLE_RX_MS * 1000, LORA_IDLE_SLEEP_MS * 1000);
                } else {
                    radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
                    radioModule.startReceive();
                }
            }
        }
    }

    uint32_t getMasterTime() {
        if (isMasterNode) {
            return millis();
        }
        return (uint32_t)((esp_timer_get_time() + clockOffsetUs) / 1000);
    }

    bool isSynced() {
        if (isMasterNode) return true;
        // If we lost sync for > 30 seconds (3 missed beacons), mark as unsynced
        if (synchronized && (millis() - lastSyncTime > 30000)) {
            synchronized = false;
            Serial.println("[LoRa] Clock synchronization lost! Re-entering continuous RX search mode.");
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

    uint32_t getMsUntilNextSync() {
        if (isMasterNode) {
            uint32_t now = millis();
            uint32_t elapsed = now - lastBeaconMs;
            return (elapsed >= 10000) ? 0 : (10000 - elapsed);
        }
        
        if (!synchronized) {
            return 0; // Do not sleep, stay awake to acquire beacon
        }
        
        if (pendingHeartbeat) {
            return 0; // Remain awake to transmit TDMA heartbeat
        }
        
        // Slave sleep calculation in microsecond domain
        uint64_t localUs = esp_timer_get_time();
        uint64_t masterUs = localUs + clockOffsetUs;
        
        // Find next 10-second boundary in master clock
        uint64_t nextBeaconMasterUs = ((masterUs / 10000000ULL) + 1) * 10000000ULL;
        uint64_t nextBeaconLocalUs = nextBeaconMasterUs - clockOffsetUs;
        
        if (nextBeaconLocalUs <= localUs) {
            return 0;
        }
        
        uint32_t msToNext = (uint32_t)((nextBeaconLocalUs - localUs) / 1000);
        
        // Guard Window: wake up 2 ms early (which comfortably covers the 1.5 ms guard window)
        return (msToNext > 2) ? (msToNext - 2) : 0;
    }

    static bool isTargetOnline(uint8_t target_node_id) {
        if (target_node_id == 0xFF) {
            // Check actual expected followers (Node B, C, D, E -> indices 0, 1, 2, 3)
            return slaveTrackers[0].online && slaveTrackers[1].online && slaveTrackers[2].online && slaveTrackers[3].online;
        } else if (target_node_id >= 1 && target_node_id <= 4) {
            return slaveTrackers[target_node_id - 1].online;
        }
        return true;
    }

    bool isNodeOnline(uint8_t nodeId) {
        if (nodeId == 0) return true; // Master is always online locally
        if (nodeId == 0xFF) {
            return slaveTrackers[0].online && slaveTrackers[1].online && slaveTrackers[2].online && slaveTrackers[3].online;
        }
        if (nodeId >= 1 && nodeId <= 4) {
            return slaveTrackers[nodeId - 1].online;
        }
        return false;
    }

    bool isNodeBusy(uint8_t nodeId) {
        uint32_t now = millis();
        if (nodeId == 0) {
            return masterBusyUntilMs > now;
        }
        if (nodeId == 0xFF) {
            if (masterBusyUntilMs > now) return true;
            for (int i = 0; i < 4; i++) {
                if (slaveTrackers[i].isPlaying || slaveTrackers[i].busyUntilMs > now) {
                    return true;
                }
            }
            return false;
        }
        if (nodeId >= 1 && nodeId <= 4) {
            return slaveTrackers[nodeId - 1].isPlaying || (slaveTrackers[nodeId - 1].busyUntilMs > now);
        }
        return false;
    }

    void markNodeBusy(uint8_t nodeId, uint32_t durationMs) {
        uint32_t endMs = millis() + durationMs;
        if (nodeId == 0) {
            masterBusyUntilMs = endMs;
        } else if (nodeId == 0xFF) {
            masterBusyUntilMs = endMs;
            for (int i = 0; i < 4; i++) {
                slaveTrackers[i].busyUntilMs = endMs;
            }
        } else if (nodeId >= 1 && nodeId <= 4) {
            slaveTrackers[nodeId - 1].busyUntilMs = endMs;
        }
    }

    static void sendWakeUpIfNeeded(uint8_t target_node_id) {
        uint32_t now = millis();
        if (now - lastMasterInteractionTime > LORA_STANDBY_TIMEOUT_MS) {
            Serial.printf("[LoRa] Slaves assumed in IDLE. Sending Wake-Up packet for Node %d (long preamble)...\n", target_node_id);
            
            SpiLock lock;
            
            radioModule.setPreambleLength(LORA_IDLE_PREAMBLE_SYMS);
            
            WakeUpPacket wakeUp;
            wakeUp.type = PacketType::WAKE_UP;
            wakeUp.target_node_id = target_node_id;
            
            int state = radioModule.transmit((uint8_t*)&wakeUp, sizeof(WakeUpPacket));
            if (state == RADIOLIB_ERR_NONE) {
                Serial.println("[LoRa] Wake-Up packet transmission complete.");
            } else {
                Serial.printf("[LoRa] Wake-Up transmission failed, code: %d\n", state);
            }
            
            radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
            setSystemState(systemState, true);
            vTaskDelay(pdMS_TO_TICKS(50));
        }
        lastMasterInteractionTime = now;
    }

    void broadcastPlayTrigger(const char* filename, uint32_t delayMs, const NodeConfig* nodeConfigs, uint8_t target_node_id) {
        if (!isMasterNode) return;

        bool targetOnline = isTargetOnline(target_node_id);
        if (!targetOnline) {
            Serial.printf("[LoRa] Target node(s) offline. Sending long-preamble Wake-Up for Node %d first...\n", target_node_id);
            
            // Send the long-preamble Wake-Up packet
            {
                SpiLock lock;
                radioModule.setPreambleLength(LORA_IDLE_PREAMBLE_SYMS);
                
                WakeUpPacket wakeUp;
                wakeUp.type = PacketType::WAKE_UP;
                wakeUp.target_node_id = target_node_id;
                
                int state = radioModule.transmit((uint8_t*)&wakeUp, sizeof(WakeUpPacket));
                if (state == RADIOLIB_ERR_NONE) {
                    Serial.println("[LoRa] Wake-Up packet transmission complete.");
                } else {
                    Serial.printf("[LoRa] Wake-Up transmission failed, code: %d\n", state);
                }
                
                radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
                setSystemState(systemState, true);
            }

            vTaskDelay(pdMS_TO_TICKS(50));

            // Transmit immediate Sync Beacon so they can synchronize immediately
            broadcastSyncBeacon();
            
            // Wait up to 1 second for offline targets to wake up and sync
            uint32_t startWait = millis();
            const uint32_t maxWaitMs = 1000;
            Serial.println("[LoRa] Waiting up to 1 second for offline targets to sync...");
            while (millis() - startWait < maxWaitMs) {
                vTaskDelay(pdMS_TO_TICKS(50)); // Yield to task_lora to process incoming sync requests
                if (isTargetOnline(target_node_id)) {
                    Serial.printf("[LoRa] Offline targets synchronized after %lu ms. Proceeding to play.\n", millis() - startWait);
                    break;
                }
            }
            if (!isTargetOnline(target_node_id)) {
                Serial.println("[LoRa] Timeout waiting for targets to sync (some may be permanently offline). Proceeding anyway.");
            }
        } else {
            sendWakeUpIfNeeded(target_node_id);
        }

        waitForTxComplete();

        uint32_t triggerDelay = delayMs;
        if (triggerDelay < 50) {
            triggerDelay = 50;
        }
        uint32_t targetMasterTime = getMasterTime() + triggerDelay;
        lastMasterInteractionTime = millis();

        PlayTriggerPacket trigger;
        trigger.type = PacketType::PLAY_TRIGGER;
        trigger.target_node_id = target_node_id;
        trigger.playTime = targetMasterTime;
        strncpy(trigger.filename, filename, sizeof(trigger.filename) - 1);

        // Copy the configurations for Nodes B to E (indices 1 to 4) into the trigger payload (indices 0 to 3)
        if (nodeConfigs) {
            memcpy(trigger.nodeConfigs, &nodeConfigs[1], sizeof(trigger.nodeConfigs));
        } else {
            memset(trigger.nodeConfigs, 0, sizeof(trigger.nodeConfigs));
        }

        // Before sending, update the volume_gain and dsp_mode inside nodeConfigs using the Master's current state
        float curVol = getTargetVolume_log();
        uint8_t curDsp = (uint8_t)currentDspMode;
        for (int i = 0; i < 4; i++) {
            trigger.nodeConfigs[i].setVolume(curVol);
            trigger.nodeConfigs[i].dsp_mode = curDsp;
        }

        // Update trackers for sent config and timestamp
        uint32_t nowTime = millis();
        if (target_node_id == 0xFF) {
            for (int i = 0; i < 4; i++) {
                slaveTrackers[i].lastSentTimestamp = nowTime;
                slaveTrackers[i].config = trigger.nodeConfigs[i];
            }
        } else if (target_node_id >= 1 && target_node_id <= 4) {
            int idx = target_node_id - 1;
            slaveTrackers[idx].lastSentTimestamp = nowTime;
            slaveTrackers[idx].config = trigger.nodeConfigs[idx];
        }

        // Broadcast to all nodes (first copy)
        startNonBlockingTransmit((uint8_t*)&trigger, sizeof(PlayTriggerPacket));

        // Delay 10 ms and send duplicate copy to protect against active Slave sync request collisions
        vTaskDelay(pdMS_TO_TICKS(10));
        startNonBlockingTransmit((uint8_t*)&trigger, sizeof(PlayTriggerPacket));

        // Also schedule locally (using local Master config)
        if (nodeConfigs) {
            activeDqsDegrees = nodeConfigs[NODE_ID].getDqsDegrees();
            activeDfsFreq_mHz = nodeConfigs[NODE_ID].getDfsFreqMhz();
            Serial.printf("[LoRa] Master applied local config: DQS=%d deg, DFS=%d mHz\n", 
                          activeDqsDegrees, activeDfsFreq_mHz);
        } else {
            activeDqsDegrees = 0;
            activeDfsFreq_mHz = 0;
        }

        if (filename && strlen(filename) > 0) {
            uint32_t estMs = estimateAudioDurationMs(filename);
            markNodeBusy(target_node_id, estMs);
        }

        strncpy(pendingPlayFile, filename, sizeof(pendingPlayFile) - 1);
        pendingPlayMasterTime = targetMasterTime;
        hasPendingPlay = true;

        Serial.printf("[LoRa] Master broadcasted play trigger: %s at time: %u (Slave: %u, Delay: %u ms)\n", 
                      filename, targetMasterTime, trigger.playTime, delayMs);
    }

    void broadcastSyncBeacon() {
        if (!isMasterNode) return;
        
        SyncBeaconPacket beacon;
        beacon.type = PacketType::SYNC_BEACON;
        float curVol = getTargetVolume_log();
        beacon.volume_gain = (uint8_t)constrain(roundf(curVol * 255.0f), 0, 255);
        beacon.dsp_mode = (uint8_t)currentDspMode;
        beacon.seq = ++beaconSequence;
        beacon.t_master = esp_timer_get_time();

        SpiLock lock;
        radioModule.setPreambleLength(LORA_STANDBY_PREAMBLE_SYMS);
        int state = radioModule.transmit((uint8_t*)&beacon, sizeof(SyncBeaconPacket));
        if (state == RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] Broadcasted Sync Beacon | Seq: %u | t_master: %llu us | Vol: %.3f | DSP Mode: %d\n", 
                          beacon.seq, beacon.t_master, curVol, currentDspMode);
            lastBeaconMs = millis(); // Reset periodic beacon timer
        } else {
            Serial.printf("[LoRa] Failed to transmit Sync Beacon, code: %d\n", state);
        }
        radioModule.startReceive();
    }

    bool checkHardwareConnection() {
        if (loraInitialized) {
            return true;
        }
        if (loraTxActive) {
            return true;
        }

        SpiLock lock;

        // Read OCP Configuration register (0x08E7)
        uint8_t val = radioMod->SPIreadRegister(0x08E7);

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
            
            // Keep target time in the master time domain for both Master and Slaves
            triggerTimeOut = pendingPlayMasterTime;
            
            hasPendingPlay = false;
            return true;
        }
        return false;
    }

    bool hasPendingTrigger() {
        return hasPendingPlay;
    }

    void sendNodeAData(uint8_t buttonState) {
        static uint32_t seqNum = 0;
        static uint8_t lastSentPot2 = 0;
        static uint8_t lastSentButton = 255; // Force initial send
        static unsigned long lastSentTime = 0;

        uint8_t curPot2 = getPot_uint8(2);

        bool change = (abs((int)curPot2 - (int)lastSentPot2) >= 3) ||
                      (buttonState != lastSentButton);

        bool heartbeat = (millis() - lastSentTime >= 5000);

        if (!change && !heartbeat) {
            return; // Skip transmission if no change and heartbeat hasn't expired
        }

        if (loraTxActive) {
            // Print debug status showing BUSY --> BUSY_SKIPPED without touching SPI
            Serial.printf("[LoRa] NODE_A send | Seq: %u | Pot2: %u | Button: %d | MasterTime: %u | Status: BUSY --> BUSY_SKIPPED\n",
                          seqNum++, 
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
            Serial.printf("[LoRa] NODE_A send | Seq: --- | Pot2: %u | Button: %d | MasterTime: %u | Status: NO_BOARD --> NO_BOARD\n",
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

        // MASTER NODE: Retrieve values from button and pot2 and send as LORA package.
        NodeADataPacket packet;
        packet.type = PacketType::NODE_A_DATA;
        packet.seq = seqNum++;
        packet.timestamp = getMasterTime();
        packet.pot2 = curPot2;
        packet.buttonState = buttonState;

        // Send over LoRa asynchronously
        bool success = startNonBlockingTransmit((uint8_t*)&packet, sizeof(NodeADataPacket));
        if (success) {
            lastSentPot2 = curPot2;
            lastSentButton = buttonState;
            lastSentTime = millis();
            for (int i = 0; i < 4; i++) {
                slaveTrackers[i].lastSentTimestamp = lastSentTime;
            }
        } else if (!loraTxActive) {
            lastTxState = RADIOLIB_ERR_TX_TIMEOUT;
        }

        // Print debug status showing IDLE --> ASYNC_QUEUED or IDLE --> TX_FAILED
        Serial.printf("[LoRa] NODE_A send | Seq: %u | Pot2: %u | Button: %d | MasterTime: %u | Status: IDLE --> %s\n",
                      packet.seq, 
                      packet.pot2, 
                      buttonState, 
                      packet.timestamp,
                      success ? "ASYNC_QUEUED" : "TX_FAILED"
                    );
    }

    void sleep() {
        if (loraInitialized) {
            SpiLock lock;
            radioModule.sleep();
            radioMode = 4; // SLEEP
        }
    }

    void wakeup() {
        if (loraInitialized) {
            SpiLock lock;
            radioModule.standby();
            radioModule.startReceive();
            radioMode = 3; // RX
        }
    }

    void printSlaveStatusTable() {
        Serial.println("\n--- [SLAVE MONITORING TABLE] ---");
        Serial.printf("%-8s | %-8s | %-8s | %-10s | %-10s | %-7s | %-6s | %-9s | %-9s\n",
                      "Node ID", "Name", "Status", "Last Seen", "Last Sent", "Battery", "Volume", "DQS (deg)", "DFS (mHz)");
        Serial.println("---------------------------------------------------------------------------------------------");
        
        uint32_t now = millis();
        for (int i = 0; i < 4; i++) {
            char nameChar = 'B' + i; // Node B, C, D, E
            String nodeName = String("Node ") + nameChar;
            String slaveLabel = String("Slave ") + (i + 1);
            
            bool isOnline = slaveTrackers[i].online && (now - slaveTrackers[i].lastSeenTimestamp <= 60000);
            String statusStr = isOnline ? "ONLINE" : "OFFLINE";
            
            String lastSeenStr = "never";
            if (slaveTrackers[i].lastSeenTimestamp != 0) {
                lastSeenStr = String((float)(now - slaveTrackers[i].lastSeenTimestamp) / 1000.0f, 2) + "s";
            }
            
            String lastSentStr = "never";
            if (slaveTrackers[i].lastSentTimestamp != 0) {
                lastSentStr = String((float)(now - slaveTrackers[i].lastSentTimestamp) / 1000.0f, 2) + "s";
            }
            
            String batStr = "N/A";
            if (slaveTrackers[i].vBat != 0) {
                batStr = String((float)slaveTrackers[i].vBat / 10.0f, 1) + " V";
            }

            float vol = slaveTrackers[i].config.getVolume();
            int volPct = (int)roundf((vol / VOLUME_LOG_MAX) * 100.0f);
            if (volPct < 0) volPct = 0;
            if (volPct > 100) volPct = 100;
            
            String volStr = String(volPct) + "%";
            String dqsStr = String(slaveTrackers[i].config.getDqsDegrees()) + " deg";
            String dfsStr = String(slaveTrackers[i].config.getDfsFreqMhz()) + " mHz";
            
            Serial.printf("%-8s | %-8s | %-8s | %10s | %10s | %7s | %6s | %9s | %9s\n",
                          nodeName.c_str(),
                          slaveLabel.c_str(),
                          statusStr.c_str(),
                          lastSeenStr.c_str(),
                          lastSentStr.c_str(),
                          batStr.c_str(),
                          volStr.c_str(),
                          dqsStr.c_str(),
                          dfsStr.c_str()
                         );
        }
        Serial.println("---------------------------------------------------------------------------------------------\n");
    }

} // namespace TimeSyncLoRa
