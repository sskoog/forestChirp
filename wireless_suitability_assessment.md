# Suitability Assessment: LoRa vs. ESP-NOW (LR) for Forest Audio Nodes

This document provides a detailed power budget, range propagation, and update capability analysis comparing **LoRa (SX1262)** versus **ESP-NOW Long Range (LR) Mode** on the Seeed Studio XIAO ESP32-S3 for a week-long, battery-powered forest installation.

---

## 1. Battery Power Budget Calculation

### Hardware Constants
*   **Power Source:** 3S 18650 Li-ion battery pack (Nominal: 11.1 V | Capacity benchmark: **3000 mAh / 33.3 Wh**).
*   **Target Duration:** 1 week (7 days = 168 hours).
*   **Power Conversion:** DC-DC buck converter stepping down 11.1 V to 3.3 V / 5.0 V (Efficiency benchmark: **85%**).

To run for exactly 168 hours, the maximum allowable average current draw from the battery must be:
$$\text{Max Battery Current} = \frac{3000\text{ mAh}}{168\text{ hours}} \approx 17.85\text{ mA (at 11.1 V)}$$

Factoring in the 85% conversion efficiency of the buck converter, the maximum average current budget on the **3.3 V system rail** is:
$$\text{Max 3.3V Current Budget} = 17.85\text{ mA} \times \frac{11.1\text{ V}}{3.3\text{ V}} \times 0.85 \approx \mathbf{51.1\text{ mA}}$$

---

## 2. Active Audio Playback Energy Fraction
*   **Clip Length:** 5 seconds, played 12 times a day (1 minute of active playback per day).
*   **Amplifier Draw (12V PVCC):** ~500 mA average during playback peak ($\approx 6.0\text{ W}$).
*   **MCU + DAC Draw (3.3V):** ~100 mA ($\approx 0.33\text{ W}$).
*   **Active Playback Energy per Day:** $6.33\text{ W} \times \frac{60\text{ seconds}}{3600\text{ seconds}} \approx 0.105\text{ Wh}$ per day.
*   **Weekly Audio Energy:** $0.105\text{ Wh} \times 7\text{ days} = \mathbf{0.735\text{ Wh}}$ (only **2.2%** of the battery's 33.3 Wh capacity).

> [!NOTE]
> Active audio playback consumes a negligible fraction of the energy. **The absolute bottleneck for battery survival is the standby/listening current of the wireless radio and MCU.**

---

## 3. Wireless Protocol Comparison

### Scenario A: ESP-NOW Long Range (LR) Mode
ESP-NOW LR mode uses a specialized 2.4 GHz Espressif PHY layer that lowers the bitrate to increase receiver sensitivity (range). However, **it does not reduce the radio's active RX current**.

#### 1. Continuous Listening (Active RX)
*   To receive random playback triggers instantly, the Wi-Fi receiver must stay ON.
*   **ESP32-S3 Wi-Fi RX Current:** **~90 mA** continuous.
*   **Calculated Battery Lifespan:** $\approx 3.9$ days (**FAILED**).

#### 2. Duty-Cycled Listening (Sleep & Wake)
*   Node wakes up every 20 seconds, connects to ESP-NOW, listens for a sync packet/trigger for 200 ms, then goes back to deep sleep.
*   **Average Standby Current:** $(1\% \text{ duty} \times 90\text{ mA}) + (99\% \text{ sleep} \times 0.7\text{ mA}) \approx \mathbf{1.6\text{ mA}}$.
*   **Calculated Battery Lifespan:** **>100 days** (**PASSED**).
*   *Trade-off:* The master cannot trigger instant sound effects. Any playback command will have a variable latency of up to 20 seconds.

---

### Scenario B: LoRa (SX1262)
LoRa operates in the sub-GHz band (915 MHz) and is optimized for low-power listening.

#### 1. Continuous Listening (Active RX with MCU Light-Sleep)
*   The SX1262 is kept in continuous receive mode (**7.6 mA**).
*   The ESP32-S3 is placed in Light-Sleep mode (~15 mA) and wakes up instantly via a GPIO interrupt on `LORA_DIO1` when a packet is decoded.
*   **Average Standby Current:** $7.6\text{ mA} + 15\text{ mA} \approx \mathbf{22.6\text{ mA}}$.
*   **Calculated Battery Lifespan:** $\approx \mathbf{16.2\text{ days}}$ (**PASSED with instant trigger latency**).

#### 2. Low-Power Listening (CAD Mode)
*   The SX1262 uses Channel Activity Detection (CAD). It sleeps most of the time, waking up for 1 ms every 100 ms to check for a LoRa preamble. If a preamble is detected, it triggers the ESP32 to wake up from Deep Sleep.
*   **Average Standby Current:** **< 1.5 mA**.
*   **Calculated Battery Lifespan:** **>100 days** (**PASSED with <100ms trigger latency**).

---

## 4. Pros & Cons Matrix (Existing Hardware)

| Parameter | LoRa (SX1262) | ESP-NOW Long Range (LR) |
| :--- | :--- | :--- |
| **Active RX Current** | **7.6 mA** (Excellent) | **90 mA** (Poor) |
| **Forest Range (Monopole)** | **300 - 600 meters** (Excellent) | **25 - 40 meters** (Poor, high attenuation) |
| **Preamble CAD Sleep** | Supported (< 1.5 mA standby) | Not Supported |
| **Instant Trigger Latency** | **< 100 ms** (Continuous or CAD) | **20+ seconds** (If duty-cycled for battery) |
| **Protocol Overhead** | High (250-byte custom binary packets) | Low (Direct frame injection) |
| **Smartphone Compatibility** | None | None (Proprietary Espressif PHY) |

---

## 5. OTA and Audio File Upload Capabilities

### ESP-NOW LR Bitrate & File Transfer Projections
ESP-NOW LR provides raw physical layer (PHY) speeds of **250 Kbps** and **500 Kbps**. In a challenging forest environment (multipath scattering, tree absorption, and frame dropouts), the usable application-layer throughput drops significantly depending on location:

*   **Ideal Conditions / Short Range (10m):** ~100 Kbps to 150 Kbps
*   **Challenging / Edge of Range (40m - 70m):** ~10 Kbps to 40 Kbps (due to high packet drop and ACK/NACK retransmissions)

#### Estimated Upload Durations:
*   **10-Second MP3 Sound Clip (~100 KB):**
    *   *At 100 Kbps (Ideal):* ~8 seconds
    *   *At 20 Kbps (Edge):* ~40 seconds
*   **Firmware Binary (~1 MB):**
    *   *At 100 Kbps (Ideal):* ~1.3 minutes
    *   *At 20 Kbps (Edge):* ~6.7 minutes (unstable, high probability of failure mid-transfer due to connection loss)

### 📡 LoRa OTA Bitrate Comparison (SX1262)
LoRa's raw payload throughput at SF7 / 125 kHz is only **~2 Kbps to 3 Kbps** (due to spreading factor time-on-air overhead). 
*   Uploading a **100 KB MP3** over LoRa would take **~6.7 minutes**.
*   Uploading a **1 MB Firmware** over LoRa would take **~1.1 hours** of continuous transmission, making it completely impractical for binary uploads.

---

## 6. Recommended Maintenance & Update Strategy
To avoid compiling complex reliable-delivery protocols over connectionless long-range links and to bypass smartphone incompatibility, the forest nodes utilize a **decoupled wireless architecture**:

1.  **Low-Power Sync Mode (Normal State):** Nodes remain in the trees, maintaining time-synchronization and waiting for playback triggers via LoRa or duty-cycled ESP-NOW.
2.  **Local High-Speed Maintenance (Walk-up):**
    *   The maintenance operator walks up to the target tree (within 5–10 meters).
    *   Pressing the node's built-in button (GPIO21) for **3 seconds** triggers the node to exit low-power sync and enter **OTA Mode**.
    *   The node spins up a standard, high-speed Wi-Fi Access Point (operating at **54 - 72 Mbps**).
    *   The operator connects their phone to the node's Wi-Fi network and accesses the local web portal (`192.168.4.1`).
    *   A **1 MB firmware or new MP3 sound file** is uploaded directly from the phone in **under 2 seconds**.
    *   The node automatically reboots and returns to low-power forest operations.
