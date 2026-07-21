# DSP Mode & Control Guide

This document describes the parameters, constants, and variables for all five DSP modes in the forestChirp distributed audio network, along with the mechanisms for modifying them during runtime.

---

## 1. Global Runtime Control

### DSP Mode Selection (currentDspMode)
The DSP mode determines which spatial rendering algorithm is executed on the audio samples.
* **Range:** 0 to 4
* **Serial Command:** `m <mode_number>` (e.g., `m0` sets Mode 0, `m4` sets Mode 4)
* **LoRa Sync:** Broadcasters send play triggers that synchronize the target mode across receiver nodes on playback start. In addition, updates to the Master node's DSP mode are immediately synchronized during active playback using periodic and triggered `SYNC_BEACON` packets.

### Node Volume Gain
Overall gain coefficient scaled linearly (0.0 to 1.0) and converted to a logarithmic gain curve inside the audio driver.
* **Serial Command:** `v <percentage>` (e.g., `v50` sets the volume to 50%)
* **LoRa Parameter:** Adjusted via the `volume_gain` field (0 to 255) inside the `NodeConfig` structure of the `PLAY_TRIGGER` packet, or synchronized in real-time during playback via the `volume_gain` field of the `SYNC_BEACON` packet.

---

## 2. DSP Parameter Matrix

| DSP Mode | Parameter / Property | Type | Default / Constant Value | How to Change at Run-Time |
| :--- | :--- | :--- | :--- | :--- |
| **Global** | **Volume Gain** | Variable | VOLUME_DEFAULT (0.02) | **Serial:** `v <pct>` (0-100)<br>**LoRa:** `volume_gain` field in `NodeConfig` packet. |
| **Mode 0**<br>(HPF & Gain) | **Mono Cutoff Freq** | Constant | 200.0 Hz (HPF_CUTOFF_CENTER) | Fixed compile-time constant. |
| **Mode 1**<br>(Distributed Chorus) | **HPF Cutoff Freq**<br><br>**Base Static Phase**<br><br>**DQS Phase Offset**<br><br>**DFS Freq Shift** | Constant<br><br>Constant<br><br>Variable<br><br>Variable | 200.0 Hz (HPF_CUTOFF_CENTER)<br><br>Node ID * 72 deg (Node A=0, B=72, C=144, D=216, E=288)<br><br>0 deg (activeDqsDegrees)<br><br>300 mHz (0.3 Hz) | Fixed compile-time constant.<br><br>Pre-computed based on compiled NODE_ID.<br><br>**Serial:** `c <node> <dqs> <dfs>`<br>**LoRa:** `dqs_phase` field in `NodeConfig`.<br><br>**Serial:** `c <node> <dqs> <dfs>`<br>**LoRa:** `dfs_freq` field in `NodeConfig`. |
| **Mode 2**<br>(Rotary Leslie) | **HPF Cutoff Freq**<br><br>**LFO Base Speed**<br><br>**LFO Speed Multiplier**<br><br>**Modulation Depth** | Constant<br><br>Constant<br><br>Variable<br><br>Variable | 200.0 Hz (HPF_CUTOFF_CENTER)<br><br>Prime list per node: {0.11, 0.13, 0.17, 0.19, 0.23} Hz<br><br>1.0x (1000 mHz = activeDfsFreq_mHz)<br><br>180 deg / pi rad (activeDqsDegrees) | Fixed compile-time constant.<br><br>Pre-computed based on compiled NODE_ID to prevent phase locks.<br><br>**Serial:** `c <node> <dqs> <dfs>` (scaled relative to 1000 mHz)<br>**LoRa:** `dfs_freq` field in `NodeConfig`.<br><br>**Serial:** `c <node> <dqs> <dfs>` (maps 0-360 deg to 0-pi rad)<br>**LoRa:** `dqs_phase` field in `NodeConfig`. |
| **Mode 3**<br>(Stepped DFS) | **HPF Cutoff Freq**<br><br>**Stepped Node Factor**<br><br>**Heterodyne Step Size** | Constant<br><br>Constant<br><br>Variable | 200.0 Hz (HPF_CUTOFF_CENTER)<br><br>Node ID multiplier (0 to 4)<br><br>400 mHz (0.4 Hz = activeDfsFreq_mHz) | Fixed compile-time constant.<br><br>Pre-computed based on compiled NODE_ID.<br><br>**Serial:** `c <node> <dqs> <dfs>` (sets the gap size in mHz)<br>**LoRa:** `dfs_freq` field in `NodeConfig`. |
| **Mode 4**<br>(Stereo Mid/Side) | **Mid HPF Cutoff**<br><br>**Side HPF Cutoff**<br><br>**Base Static Phase**<br><br>**DQS Phase Offset**<br><br>**Side DFS Freq Shift** | Constant<br><br>Constant<br><br>Constant<br><br>Variable<br><br>Variable | 200.0 Hz (HPF_CUTOFF_CENTER)<br><br>500.0 Hz (HPF_CUTOFF_SIDE)<br><br>Node ID * 72 deg (Node A=0, B=72, C=144, D=216, E=288)<br><br>0 deg (activeDqsDegrees)<br><br>200 mHz (0.2 Hz) | Fixed compile-time constant.<br><br>Fixed compile-time constant.<br><br>Pre-computed based on compiled NODE_ID.<br><br>**Serial:** `c <node> <dqs> <dfs>` (adds offset to the base phase)<br>**LoRa:** `dqs_phase` field in `NodeConfig`.<br><br>**Serial:** `c <node> <dqs> <dfs>` (calibrates Side sweep speed)<br>**LoRa:** `dfs_freq` field in `NodeConfig`. |

---

## 3. Dynamic Configuration Formats

### 3.1. Serial Console Calibration Command
To update Node configuration parameter states dynamically over the USB CLI interface, issue the `c` calibration command:
```
c <node_index> <dqs_value> <dfs_value>
```
* **node_index:** Node ID (0 = Node A, 1 = Node B, 2 = Node C, 3 = Node D, 4 = Node E)
* **dqs_value:** Dynamic Phase Offset (DQS) parameter (usually in degrees: 0 to 360)
* **dfs_value:** Dynamic Frequency Shift (DFS) parameter (usually in mHz: 0 to 2000)

*Example:* `c 3 90 200`
Configures Node D (Slave 3) with a DQS value of 90 degrees and a DFS value of 200 mHz (0.2 Hz).

### 3.2. LoRa Message Package (NodeConfig Struct)
The parameters are packed into binary structs inside the payload of a `PLAY_TRIGGER` (PacketType `0x03`) command:
```cpp
struct __attribute__((packed)) NodeConfig {
    uint8_t volume_gain;    // 0 = mute, 255 = 1.0f max gain (scaled linearly)
    uint8_t dqs_phase;      // 0 - 255 maps to 0 - 360 degrees
    uint8_t dfs_freq;       // 0 - 255 maps to 0 - 2048 mHz (1 unit = 8 mHz)
    uint8_t dsp_mode;       // DSP mode (0 to 4)
};
```
These parameters are automatically decoded and applied to the receiver node's active DSP settings when receiving LoRa trigger updates or real-time `SYNC_BEACON` (`0x06`) packets.

---

## 4. Psychoacoustic Properties & Acoustic Behavior

### Mode 0: Mono HPF & Gain (Direct Acoustic Anchor)
* **Control Parameters:** `cutOffFreq` (150–200 Hz), `volume_gain`.
* **Psychoacoustic Effect:** Direct, un-manipulated mono reproduction. Provides sharp localization vectors without spatial decorrelation. Ideal for focused vocal prompts and system notification chirps.

### Mode 1: Synthetic M/S via Parallel Hilbert Injection (Distributed Chorus)
* **Control Parameters:** `wetDryMix` ($\alpha = 0.5$), `dqs_phase` ($\theta_k = k \cdot 72^\circ$), `dfs_freq` ($\Delta f_k = 0.3$ Hz).
* **Psychoacoustic Effect:** The dry mono signal anchors the Haas precedence effect for transient sound attacks, while the Hilbert-shifted wet path creates diffuse phase slippage across the 5 speaker locations. The brain perceives a wide, enveloped acoustic field while preserving directional clarity.

### Mode 2: The Spatial Rotary (Asynchronous LFO Phase Animation)
* **Control Parameters:** Prime LFO speeds per node $\{0.11, 0.13, 0.17, 0.19, 0.23\}$ Hz, `modulationDepth` ($\beta = \pi$ rad).
* **Psychoacoustic Effect:** Continuous Phase Modulation (PM) creates organic Doppler pitch bending and sweeps acoustic interference nodes continuously across the forest. Prevents stationary standing wave dead zones.

### Mode 3: Fractional Heterodyning (Shepard Tone Space)
* **Control Parameters:** Stepped node frequency multipliers ($\Delta f_k = k \cdot 400$ mHz).
* **Psychoacoustic Effect:** Sub-Hertz Single-Sideband (SSB) frequency shifts physically heterodyne in the open air, creating gentle volume pulsing and acoustic beating between trees without musical dissonance.

### Mode 4: Stereo Mid/Side Quadrature Processing
* **Control Parameters:** Mid HPF (150 Hz), Side HPF (500 Hz), Side DQS phase ($k \cdot 72^\circ$), Side DFS shift (0.2 Hz).
* **Psychoacoustic Effect:** Keeps centered Mid information (rhythm, vocals) firmly localized, while applying Hilbert phase rotation to Side information to minimize Interaural Cross-Correlation (IACC). Reverberant sound detaches from physical speakers, making reflections sound as if they emanate from the outer boundary of the forest.
