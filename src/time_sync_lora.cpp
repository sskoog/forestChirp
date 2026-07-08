#include "time_sync_lora.h"
#include "config.h"
#include "adc.h"
#include <RadioLib.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>

volatile int loraSpiActiveCount = 0;

struct SpiLock {
    SpiLock() { loraSpiActiveCount++; }
    ~SpiLock() { loraSpiActiveCount--; }
};

extern volatile bool ampIsUnmuted;

namespace TimeSyncLoRa {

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

    // Trigger state variables
    static char pendingPlayFile[32] = {0};
    static uint32_t pendingPlayMasterTime = 0;
    static bool hasPendingPlay = false;

    bool init(bool isMaster) {
        // 1. Release the reset pin explicitly first (active-low reset)
        pinMode(LORA_RST, OUTPUT);
        digitalWrite(LORA_RST, HIGH);

        // 2. Ensure NSS is driven HIGH (deselected) on startup
        pinMode(LORA_NSS, OUTPUT);
        digitalWrite(LORA_NSS, HIGH);
        
        delay(10); // Give the SX1262 a few milliseconds to start up after reset release

        // 3. Explicitly initialize SPI with our custom pins first so register check works
        SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_NSS);

        // Safe check hardware connection first (take <1ms and non-blocking)
        if (!checkHardwareConnection()) {
            Serial.println("[LoRa] Init aborted: Wio LoRa board not detected.");
            return false;
        }

        SpiLock lock;
        isMasterNode = isMaster;
        synchronized = isMaster; // Master is always "synchronized" with itself
        clockOffset = 0;
        lastSyncTime = millis();
        hasPendingPlay = false;

        // 1. Configure the physical RF switch gate on D4 (GPIO5)
        pinMode(LORA_RF_SW, OUTPUT);
        digitalWrite(LORA_RF_SW, HIGH);

        // 2. Initialize the radio hardware using standard US915 frequency
        // We set the TCXO reference voltage to 1.6V as required by the Wio shield.
        radioModule.setTCXO(1.6);
        int state = radioModule.begin(915.0, 125.0, 7, 5, 0x12, 10, 8);
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] Init failed, code: %d\n", state);
            return false;
        }

        // Configure a 520 symbols preamble to ensure receiver overlap during the 500ms sleep window
        state = radioModule.setPreambleLength(520);
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] setPreambleLength failed, code: %d\n", state);
            return false;
        }

        // 3. Configure the SX1262's internal DIO2 to drive the RF switch path automatically
        state = radioModule.setDio2AsRfSwitch(true);
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] DIO2 RF switch setup failed, code: %d\n", state);
            return false;
        }

        // 4. Put the radio in receive mode (continuous for master, duty-cycled for slave)
        if (isMasterNode) {
            state = radioModule.startReceive();
        } else {
            state = radioModule.startReceiveDutyCycle(20, 500);
        }
        if (state != RADIOLIB_ERR_NONE) {
            Serial.printf("[LoRa] startReceive/DutyCycle failed, code: %d\n", state);
            return false;
        }

        Serial.printf("[LoRa] Initialized successfully. Role: %s\n", isMaster ? "MASTER" : "SLAVE");
        return true;
    }

    void update() {
        // Master Node Logic
        if (isMasterNode) {
            // Listen for incoming client sync requests
            if (digitalRead(LORA_DIO1) == HIGH) {
                SpiLock lock;
                // Temporarily configure D9 as input to allow SPI MISO communication
                pinMode(LORA_MISO, INPUT);
                spiAttachMISO(SPI.bus(), LORA_MISO);

                SyncPacket packet;
                int state = radioModule.readData((uint8_t*)&packet, sizeof(SyncPacket));
                if (state == RADIOLIB_ERR_NONE) {
                    if (packet.type == PacketType::SYNC_REQUEST) {
                        uint32_t t1 = millis(); // Record receipt time
                        
                        // Prepare the response packet
                        SyncPacket response;
                        response.type = PacketType::SYNC_RESPONSE;
                        response.seq = packet.seq;
                        response.t0 = packet.t0; // Echo slave's send time
                        response.t1 = t1;
                        response.t2 = millis();  // Record transmission start time

                        // Transmit response (blocking, takes ~30ms at SF7/125k)
                        radioModule.transmit((uint8_t*)&response, sizeof(SyncPacket));
                        
                        // Re-enter receive mode to listen for more requests
                        radioModule.startReceive();
                    }
                } else {
                    // Reset to receive on read error
                    radioModule.startReceive();
                }

#if (NODE_ID != 0)
                // Restore D9 pin state to output LOW if amplifier should be muted
                if (!ampIsUnmuted) {
                    pinMode(LORA_MISO, OUTPUT);
                    digitalWrite(LORA_MISO, LOW);
                }
#endif
            }
        }
        // Slave Node Logic
        else {
            uint32_t now = millis();

            // 1. Periodically send a synchronization request (every 2.5 seconds)
            if (now - lastRequestTime > 2500) {
                SpiLock lock;
                // Temporarily configure D9 as input to allow SPI MISO communication
                pinMode(LORA_MISO, INPUT);
                spiAttachMISO(SPI.bus(), LORA_MISO);

                SyncPacket request;
                request.type = PacketType::SYNC_REQUEST;
                request.seq = ++requestSequence;
                request.t0 = now; // Client send time

                // Send request packet
                radioModule.transmit((uint8_t*)&request, sizeof(SyncPacket));
                lastRequestTime = now;

                // Re-enter receive mode (duty-cycled for slave)
                radioModule.startReceiveDutyCycle(20, 500);

#if (NODE_ID != 0)
                // Restore D9 pin state to output LOW if amplifier should be muted
                if (!ampIsUnmuted) {
                    pinMode(LORA_MISO, OUTPUT);
                    digitalWrite(LORA_MISO, LOW);
                }
#endif
            }

            // 2. Poll for the incoming response or playback triggers
            if (digitalRead(LORA_DIO1) == HIGH) {
                SpiLock lock;
                // Temporarily configure D9 as input to allow SPI MISO communication
                pinMode(LORA_MISO, INPUT);
                spiAttachMISO(SPI.bus(), LORA_MISO);

                SyncPacket packet;
                int state = radioModule.readData((uint8_t*)&packet, sizeof(SyncPacket));
                if (state == RADIOLIB_ERR_NONE) {
                    uint32_t t3 = millis(); // Record response receipt time

                    if (packet.type == PacketType::SYNC_RESPONSE && packet.seq == requestSequence) {
                        // NTP clock offset calculation
                        int32_t rtt = (int32_t)(t3 - packet.t0) - (int32_t)(packet.t2 - packet.t1);
                        int32_t latency = rtt / 2;
                        
                        // The master time at t3 was: packet.t2 + latency
                        int32_t currentOffset = (int32_t)(packet.t2 + latency) - (int32_t)t3;

                        if (!synchronized) {
                            clockOffset = currentOffset;
                            synchronized = true;
                        } else {
                            // Exponential moving average filter to smooth offset measurements
                            clockOffset = (int32_t)(0.8f * clockOffset + 0.2f * currentOffset);
                        }
                        lastSyncTime = t3;
                    } 
                    else if (packet.type == PacketType::PLAY_TRIGGER) {
                        // Playback trigger received from master
                        strncpy(pendingPlayFile, packet.filename, sizeof(pendingPlayFile) - 1);
                        pendingPlayMasterTime = packet.playTime;
                        hasPendingPlay = true;
                        Serial.printf("[LoRa] Play trigger received: %s at master time: %u\n", 
                                      pendingPlayFile, pendingPlayMasterTime);
                    }
                }
                
                // Re-enter receive mode (duty-cycled for slave)
                radioModule.startReceiveDutyCycle(20, 500);

#if (NODE_ID != 0)
                // Restore D9 pin state to output LOW if amplifier should be muted
                if (!ampIsUnmuted) {
                    pinMode(LORA_MISO, OUTPUT);
                    digitalWrite(LORA_MISO, LOW);
                }
#endif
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

    void broadcastPlayTrigger(const char* filename, uint32_t delayMs) {
        if (!isMasterNode) return;

        SpiLock lock;
        // Temporarily configure D9 as input to allow SPI MISO communication
        pinMode(LORA_MISO, INPUT);
        spiAttachMISO(SPI.bus(), LORA_MISO);

        uint32_t targetMasterTime = getMasterTime() + delayMs;

        SyncPacket trigger;
        trigger.type = PacketType::PLAY_TRIGGER;
        trigger.seq = 0;
        trigger.playTime = targetMasterTime;
        strncpy(trigger.filename, filename, sizeof(trigger.filename) - 1);

        // Broadcast to all nodes
        radioModule.transmit((uint8_t*)&trigger, sizeof(SyncPacket));

        // Re-enter receive mode
        radioModule.startReceive();

#if (NODE_ID != 0)
        // Restore D9 pin state to output LOW if amplifier should be muted
        if (!ampIsUnmuted) {
            pinMode(LORA_MISO, OUTPUT);
            digitalWrite(LORA_MISO, LOW);
        }
#endif

        // Also schedule locally on the master
        strncpy(pendingPlayFile, filename, sizeof(pendingPlayFile) - 1);
        pendingPlayMasterTime = targetMasterTime;
        hasPendingPlay = true;

        Serial.printf("[LoRa] Master broadcasted play trigger: %s at time: %u\n", filename, targetMasterTime);
    }

    bool checkHardwareConnection() {
        SpiLock lock;
        // Temporarily configure D9 as input to allow SPI MISO communication
        pinMode(LORA_MISO, INPUT);
        spiAttachMISO(SPI.bus(), LORA_MISO);

        // Read OCP Configuration register (0x08E7)
        uint8_t val = radioMod->SPIreadRegister(0x08E7);

#if (NODE_ID != 0)
        // Restore D9 pin state to output LOW if amplifier should be muted
        if (!ampIsUnmuted) {
            pinMode(LORA_MISO, OUTPUT);
            digitalWrite(LORA_MISO, LOW);
        }
#endif

        // Returns true if register value is valid (neither 0x00 nor 0xFF)
        return (val != 0x00 && val != 0xFF);
    }

    bool checkPlayTrigger(char* filenameOut, uint32_t& triggerTimeOut) {
        if (hasPendingPlay) {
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

    void sendNode0Data(uint8_t buttonState) {
        static int lastTxState = RADIOLIB_ERR_NONE;

        // 1. Verify if the LoRa hardware is physically present
        bool hardwareOk = checkHardwareConnection();
        
        if (!hardwareOk) {
            static unsigned long lastWarn = 0;
            if (millis() - lastWarn > 5000) {
                lastWarn = millis();
                Serial.println("[LoRa] Wio LoRa Board not detected (SPI down). Skipping transmission.");
            }
            lastTxState = RADIOLIB_ERR_NONE; // Clear to prevent useless init attempts if board is missing
            
            // Print debug status showing NO_BOARD
            Serial.printf("[LoRa] NODE0 send - Seq: --- | Pot1: %u | Pot2: %u | Button: %d | MasterTime: %u | Status: NO_BOARD\n",
                          readPot1_uint16(), readPot2_uint16(), buttonState, getMasterTime());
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

        SpiLock lock;
        // MASTER NODE: Retrieve values from button, pot1, pot2 and send as LORA package.
        static uint32_t seqNum = 0;
        
        Node0DataPacket packet;
        packet.type = PacketType::NODE0_DATA;
        packet.seq = seqNum++;
        packet.timestamp = getMasterTime();
        // Read from the existing scaled pot helper functions
        packet.pot1 = readPot1_uint16(); // POT_DSP_PIN (D9 / Pot 2)
        packet.pot2 = readPot2_uint16(); // POT_VOL_PIN (D5 / Pot 1)
        packet.buttonState = buttonState;

        // Send over LoRa
        int state = radioModule.transmit((uint8_t*)&packet, sizeof(Node0DataPacket));
        lastTxState = state; // Save state for next check

        // Re-enter receive mode
        radioModule.startReceive();

#if (NODE_ID != 0)
        // Restore D9 pin state to output LOW if amplifier should be muted
        if (!ampIsUnmuted) {
            pinMode(LORA_MISO, OUTPUT);
            digitalWrite(LORA_MISO, LOW);
        }
#endif

        // Print debug status
        Serial.printf("[LoRa] NODE0 send - Seq: %u | Pot1: %u | Pot2: %u | Button: %d | MasterTime: %u | Status: %s\n",
                      packet.seq, packet.pot1, packet.pot2, buttonState, packet.timestamp,
                      state == RADIOLIB_ERR_NONE ? "OK" : ("FAIL (" + String(state) + ")").c_str());
    }

} // namespace TimeSyncLoRa
