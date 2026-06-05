# forestChirp

**Fancy synchronized forest chirps - An outdoor audio experience**

## Project Overview
forestChirp is a DIY audio art installation consisting of five wireless, battery-powered audio nodes (speakers). These nodes are designed to be hung in trees within a forest environment to produce sounds that mimic birds chirping and other natural forest sounds.

### The Twist
There is a humoristic twist to the installation: every now and then, the "bird sounds" will go bonkers and sing surprising melodies. These can happen in or out of sync with each other (e.g., singing in canon or in/off harmonic), chirping to the tune of known melodies, or even sounding like animals that are not natural to the local habitat.

## Goals
This project is primarily focused on designing the **hardware** required to facilitate this art installation. The hardware needs to be:
- **Wireless:** Capable of communicating or syncing over the air.
- **Battery-powered:** Able to sustain operation outdoors without wired power.
- **Weather-resistant:** Suitable for hanging in trees.

*More details on the software implementation will be added as the project progresses.*

## Hardware Components
To build the 5 audio nodes, the following hardware components have been selected:

### Microcontroller and Communication
- **[ESP32-S3 with LoRa 868 MHz](https://www.aliexpress.com/item/1005008094638318.html):** Serves as the main brain for processing audio and controlling logic, with LoRa providing long-range wireless communication to sync nodes.

### Audio Storage
- **Internal Flash Memory:** Instead of an external SD card, the project utilizes the ESP32-S3's internal 8 MB flash memory. Allocating ~4.8 MB to a LittleFS partition provides enough space for 13 to 20 minutes of continuous mono MP3 audio (at 32-48 kbps), which is more than sufficient for hundreds of short bird chirps and melodies. This design choice reduces component count, simplifies wiring, and significantly lowers power consumption.

### Audio Processing and Amplification
- **[PCM5102A I2S Audio DAC Module](https://www.aliexpress.com/item/1005012309127592.html):** Converts the digital audio signal from the ESP32 to a high-quality analog signal.
- **[TPA3118 Mono Audio Amplifier Module](https://www.aliexpress.com/item/1005006733031132.html):** Amplifies the analog audio to drive the speaker.
- **Visaton FR 8 WP Audio Driver:** A weather-resistant, full-range 8 cm speaker to play the chirps and melodies. ([4 Ohm version](https://www.soundimports.eu/en/visaton-fr-8-wp-4.html) / [8 Ohm version](https://www.soundimports.eu/en/visaton-fr-8-wp-8.html))

### Power Source
- **[18650 NCR18650B Li-ion Cells](https://www.aliexpress.com/item/1005011987484509.html):** High-capacity rechargeable batteries to power the nodes.
- **[18650 3S Battery Cell Holder](https://www.aliexpress.com/item/1005010478463080.html):** Holds three 18650 cells, providing a ~11.1V to 12.6V power supply, which is well-suited for driving the TPA3118 amplifier.

### Enclosure
The enclosure is constructed from various 75 mm plastic pipes to create a flexible, air-tight, and weather-resistant casing that can be hung in trees:
- [Flexible bend (75 mm)](https://www.biltema.se/bygg/vvs/sanitet-och-vatten/avlopp/inomhusavlopp-graa/inomhusavlopp-graa-75-mm/avloppsboj-flex-75-mm-2000059000)
- [87° bend (75 mm)](https://www.biltema.se/bygg/vvs/sanitet-och-vatten/avlopp/inomhusavlopp-graa/inomhusavlopp-graa-75-mm/avloppsboj-87-75-mm-2000058976)
- [Slip coupling (75 mm)](https://www.biltema.se/bygg/vvs/sanitet-och-vatten/avlopp/inomhusavlopp-graa/inomhusavlopp-graa-75-mm/avloppsror-skjutmuff-75-mm-2000059003)
- [End plug (75 mm)](https://www.biltema.se/bygg/vvs/sanitet-och-vatten/avlopp/inomhusavlopp-graa/inomhusavlopp-graa-75-mm/avloppsror-andstopp-75-mm-2000059011)

## Hardware Architecture
The following diagram illustrates how the chosen modules connect to each other, including the specific GPIO pins on the XIAO ESP32-S3 used to control the audio and power modules.

```mermaid
flowchart TD
    %% Define Nodes
    Batt[3S 18650 Battery Pack<br>11.1V - 12.6V]
    Buck[DC/DC Buck Converter<br>12V to 5V]
    
    subgraph Control [Control & Comm]
        ESP[XIAO ESP32-S3]
        LoRa[Wio SX1262 LoRa]
    end
    
    subgraph Audio [Audio Processing]
        DAC[PCM5102A I2S DAC]
        Amp[TPA3118 Mono Amplifier]
        Spk((Visaton FR 8 WP))
    end

    %% Power Routing
    Batt -- 12V VCC --> Amp
    Batt -- 12V VCC --> Buck
    Buck -- 5V VCC --> ESP
    Buck -- 5V VCC --> DAC
    
    %% Ground Routing
    Batt -. GND .-> Buck
    Batt -. GND .-> Amp
    Buck -. GND .-> ESP
    Buck -. GND .-> DAC
    
    %% Signal Routing
    ESP -- "GPIO 8 (D8) -> BCLK" --> DAC
    ESP -- "GPIO 9 (D9) -> LRCK" --> DAC
    ESP -- "GPIO 10 (D10) -> DIN" --> DAC
    
    %% LoRa is pre-wired on the XIAO kit, but we show logical connection
    ESP <-->|"Internal SPI (SCK, MISO, MOSI, NSS)"| LoRa
    
    %% Audio Routing
    DAC -- "Analog Audio L-Out -> IN" --> Amp
    Amp -- "Amplified Signal (+/-)" --> Spk
    
    %% Power Management
    ESP -- "GPIO 3 (D3) -> SD/MUTE Pin" --> Amp

    classDef power fill:#f9d0c4,stroke:#333,stroke-width:2px;
    classDef logic fill:#d4e6f1,stroke:#333,stroke-width:2px;
    classDef audio fill:#d5f5e3,stroke:#333,stroke-width:2px;
    
    class Batt,Buck power;
    class ESP,LoRa logic;
    class DAC,Amp,Spk audio;
```
