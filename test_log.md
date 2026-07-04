# Test log
Forest Chirp


## 2026-07-04
Soldered all modules together:
* LED-button to LORA-module break-out pins
  * Button --> RST (XIAO D2)
  * LED --> XIAO D7
  * GND/anode --> XIAO GND
* Voltage divider 330k/100k --> XIAO D0
* Buck converter 12 V to 5 V to DAC-board, then supplying XIAO through dupont cables
* Battery box supplied with external power supply --> Power amplifier's VIN
* Amplifier's shutdown pin --> XIAO D3
* DAC left analog out --> power amplifier
* Power amplifier out to 1x 4 Ohm Visatron driver
* DAC I2S pins according to schematics.

### Current consumption
According to external power supply:
* At 9.0 V supply:
  * Idle/programming: 30 mA
  * Playing sounds (at default volume=63): 70 mA
* At 12.0 V:
  * Idle/programming: <10 mA
  * Amplifier active, no sounds: 40 mA
  * Playing sounds (at default volume=63): 60 mA

### Issues: 
* Cannot program while external power supply is on. Need to turn off power supply for PC to detect USB-device
  * Programming works ok only when power supply is off, and XIAO is powered through USB from PC
* ESP32 is playing sounds non-stop when LORA-board is plugged in, regardless if button and status LED is connected to LORA-module break-out pins or not.
* Debugging with serial port usin platform-IO:
  * python -m platformio device monitor -b 115200
* Noise from 5 V DC/DC interacting with PC USB triggers the button wake-up?
* USB-C triggering the ESP32 to wake up from sleep, and thus continously triggering sound playback?


**Final Validated Solution**:

1. **Findings on Deep Sleep Wakeup Loops**:
   * **D5 (GPIO 6) Conflict:** Physical pin **D5** is connected via the B2B connector to the SX1262's RF switch control line (`LORA_RF_SW1`). During deep sleep, the RF switch circuit pulls this line **LOW** (0V) to select a low-power mode, overriding the ESP32's internal pull-up and triggering an immediate wakeup.
   * **D2 (GPIO 3) Conflict:** Physical pin **D2** is connected to the radio reset pin (`LORA_RST`). When the radio is put into deep sleep (`radio.sleep()`), it shuts down its internal regulators, causing its reset line to be internally pulled **LOW** (0V). This again triggered the active-low EXT1 wakeup immediately upon entering sleep.

2. **The Final Conflict-Free Routing**:
   * **BUTTON_PIN -> D3 (GPIO 4)**: Move the button to D3. D3 is connected to **`LORA_SPI_NSS`** (Radio Chip Select), which is held **HIGH** during sleep. This prevents the sleep-loop.
   * **AMP_SD_PIN -> D2 (GPIO 3)**: Move the amplifier shutdown pin to D2. During sleep, we hold D2 **LOW**. This keeps the amplifier safely shut down *and* holds the radio reset pin LOW, reducing standby current.
   * **LED_PIN -> D5 (GPIO 6)**: Move the status LED to D5. Driving it HIGH (ON) or LOW (OFF) is safe and has no effect on the radio since it is asleep during playback.
   * **I2S_LRCK -> D7 (GPIO 44)**: Kept on D7 (completely free of LoRa).

3. **Software SPI NSS Release**:
   * In `setup()`, we initialize the radio (leaving D2 in high-impedance mode to allow reset control) and put it to sleep. Immediately after, we call:
     ```cpp
     pinMode(BUTTON_PIN, INPUT_PULLUP);
     ```
     This releases `D3` (NSS) from the SPI CS controller, turning it into a passive button input during normal awake playback.

4. **Result**:
   * The system successfully enters deep sleep and sleeps for the configured interval.
   * The button on **D3** wakes up the ESP32 instantly on command.
   * The radio initializes successfully (`success!`).
   * No more sleep loops!
