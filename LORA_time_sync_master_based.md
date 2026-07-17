# Deterministic LoRa Time Synchronization Protocol
**Hardware:** ESP32-S3 & Semtech SX1262 (Seeed Studio XIAO ESP32S3)
**Objective:** Master-initiated, sub-10 ms time synchronization across a distributed outdoor node network while minimizing slave battery consumption.

---

## 1. Architectural Paradigm Shift: Synchronous Wake-up
Standard LoRa does not natively support synchronous connections. Shifting from a slave-polled architecture (asynchronous ALOHA) to a master-initiated broadcast requires implementing a deterministic **Time-Slotted MAC (Medium Access Control)**. 

Since slaves must know *when* the beacon arrives to avoid keeping their receivers constantly active and draining the battery, all nodes must agree to enter low-power sleep modes and wake up concurrently at mathematically predictable intervals.

---

## 2. Sleep State Management (Light Sleep vs. Deep Sleep)
To maintain sub-10 ms precision over 30-second sleep intervals, the system must utilize **ESP32 Light Sleep** (`esp_light_sleep_start()`), not Deep Sleep.

*   **Deep Sleep Deficit:** Deep sleep shuts down the main 40 MHz XTAL and defaults to the internal 150 kHz RC oscillator, which has thermal drift exceeding 5%. Over a 30-second interval, a 5% drift yields $1.5\text{ s}$ of error, completely destroying the sub-10 ms sync window.
*   **Light Sleep Advantage:** Light sleep keeps the main APB clock and high-resolution timers (`esp_timer`) running off the 40 MHz XTAL ($\approx 20\text{ ppm}$ tolerance), while successfully dropping the ESP32-S3 current consumption to $\approx 1.5 - 2\text{ mA}$.

---

## 3. The Deterministic Broadcast Phase (Master)
Instead of responding to unpredictable slave requests, the Master schedules a broadcast at absolute network intervals (e.g., $T_{broadcast} \equiv 0 \pmod{30\text{ s}}$).

1.  **Preparation:** The Master wakes from light sleep $5\text{ ms}$ before the interval, prepares the SX1262 transceiver, and packages its current High-Resolution RTC microsecond timestamp into the payload.
2.  **Transmission:** The Master commands the SX1262 to transmit exactly at $T_{broadcast}$ and immediately returns to light sleep once the `TxDone` hardware interrupt fires.

---

## 4. The Slave Guard Window ($T_{guard}$)
Because the ESP32-S3 XTAL drifts up to $\pm 20\text{ ppm}$, the slave's internal clock will naturally wander by a fraction of a millisecond over the 30-second sleep phase. The slave must calculate a Guard Window ($T_{guard}$) to ensure its receiver is active just before the electromagnetic wave arrives.

*   **Maximum Drift Calculation:** $30\text{ s} \cdot 20\text{ ppm} = \pm 0.6\text{ ms}$.
*   **Guard Factor:** Applying a factor of safety for thermal variations across the physical forest yields $T_{guard} \approx 1.5\text{ ms}$.
*   **Execution:** The slave wakes up at $T_{expected\_Rx} - T_{guard}$ and activates the SX1262 RX mode, ensuring minimal battery waste.

---

## 5. Interrupt-Driven Offset Calculation (ToA Compensation)
To bypass the variable latency of the ESP32 SPI bus and the RTOS task scheduler, the SX1262 `DIO1` pin **must** be mapped to an ESP32 GPIO with an `IRAM_ATTR` hardware interrupt attached. 

When the `RxDone` interrupt fires, the slave immediately captures the exact local time: $T_{Slave\_RxDone}$.

To calculate the true clock offset, the system must mathematically compensate for the electromagnetic propagation and symbol decoding delay, formally known as the **Time on Air (ToA)**. LoRa modulation is slow; neglecting ToA will induce tens of milliseconds of static error.

The Slave calculates its new local clock offset ($\Delta$) using the following formula:

$$\Delta = (T_{Master\_Payload} + T_{ToA}) - T_{Slave\_RxDone}$$

*(Reference: For an 8-byte payload on SF7, 125 kHz BW, and CR 4/5, the ToA is exactly $31.04\text{ ms}$.)*