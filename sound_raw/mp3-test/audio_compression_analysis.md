# ESP32 Audio Compression & File Size Guide

This guide analyzes how different MP3 settings affect audio quality and file size, specifically tailored for your ESP32-S3 audio nodes. A Python compression script has been created in your workspace to help you generate and listen to these configurations.

---

## 1. Demystifying the "CBR File Size Paradox"

In your [test_log.md](file:///d:/Git_forestChirp/test_log.md), you observed a confusing phenomenon:
* *Mono in, mono out:* **1.41 MB**
* *Stereo in, stereo out:* **1.41 MB**

**Why are these sizes identical?**
This is because of **CBR (Constant Bit Rate)**. When you compress to a CBR of $192\text{ kbps}$:
1. The encoder is forced to output exactly $192,000\text{ bits}$ of data for every second of audio, regardless of how many channels, the sample rate, or how quiet/simple the audio is.
2. The math is simple:
   $$\text{File Size (MB)} = \frac{\text{Bit Rate (kbps)} \times \text{Duration (seconds)}}{8 \times 1024}$$
   $$\text{For 60s at 192 kbps} = \frac{192 \times 60}{8 \times 1024} \approx 1.406\text{ MB}$$

### The Quality Difference
Even though the file sizes are identical, **they do not sound the same**:
* **Stereo Out:** The $192\text{ kbps}$ budget is divided between the Left and Right channels (approximately $96\text{ kbps}$ per channel).
* **Mono Out:** The Left and Right channels are mixed down to a single channel. The entire $192\text{ kbps}$ budget is allocated to this single channel. **Therefore, a 192 kbps mono file has twice the data density and significantly higher quality than a 192 kbps stereo file.**

---

## 2. Choosing the Right Settings for ESP32

When designing for ESP32-S3 audio nodes, you must balance three constraints: **Flash/SD storage space**, **CPU decoding overhead**, and **Speaker hardware capability**.

### A. Channels: Mono vs. Stereo
> [!IMPORTANT]
> **Recommendation: Use Mono Output.**
* **Hardware Limit:** Most ESP32 audio nodes use a single speaker connected to a mono amplifier (e.g., MAX98357A). Storing stereo files is wasteful.
* **CPU Overhead:** If you play a stereo MP3 on a mono hardware node, the ESP32 must decode both channels and downmix them in real-time, which consumes valuable CPU clock cycles. By pre-compressing to mono, the ESP32 only decodes one channel, saving CPU and preventing audio stutter.

### B. Bitrate Mode: CBR vs. VBR
* **CBR (Constant Bit Rate):** Predictable file sizes. Best for streaming over networks where bandwidth must be guaranteed.
* **VBR (Variable Bit Rate):** Dynamically adjusts bitrate based on complexity (silence takes fewer bits, dense music takes more).
  * **VBR V9** (~65 kbps average) - Extremely small, good for speech.
  * **VBR V6** (~120 kbps average) - Great balance of quality and size.
  * **VBR V2** (~190 kbps average) - Transparent quality.
> [!TIP]
> **Recommendation:** Use **CBR** for predictability and simpler decoding, or **VBR** to maximize storage. Note that some basic ESP32 decoder libraries struggle to accurately report track progress or seek in VBR files, making CBR safer for standard projects.

### C. Sample Rate
The sample rate determines the maximum audio frequency that can be represented (Nyquist frequency = $\text{Sample Rate} / 2$):
* **44.1 kHz (CD Quality):** Captures up to $22.05\text{ kHz}$. Essential for high-fidelity music.
* **32.0 kHz (FM Quality):** Captures up to $16.0\text{ kHz}$. A great compromise; sounds excellent on small node speakers.
* **22.05 kHz (Medium):** Captures up to $11.025\text{ kHz}$. High frequencies are rolled off. Perfect for nature sounds, ambient chirps, and voice.
* **11.025 kHz (Low/Retro):** Captures up to $5.5\text{ kHz}$. Sounds like a telephone call or vintage arcade. Very muffled, but saves massive space.

---

## 3. Recommended Combinations for ESP32 Nodes

| Profile | Sample Rate | Channels | Bit Rate | Size (MB / Minute) | Target Use Case |
| :--- | :--- | :--- | :--- | :---: | :--- |
| **High Fidelity** | 44.1 kHz | Mono | 128 kbps CBR | **0.916 MB** | Complex music, high-quality nodes |
| **Standard Music** | 32.0 kHz | Mono | 96 kbps CBR | **0.687 MB** | General music clips, good balance |
| **Ambient Sounds** | 22.05 kHz | Mono | 64 kbps CBR | **0.458 MB** | Bird chirps, wind, nature ambient |
| **Voice / Lo-Fi** | 11.025 kHz | Mono | 64 kbps CBR | **0.458 MB** | System TTS voice, status indicators |
| **High Quality VBR**| 44.1 kHz | Mono | VBR V2 (~120 kbps avg)| **~0.85 MB** | Dynamic size optimization |
| **Ultra Compact VBR**| 22.05 kHz | Mono | VBR V9 (~40 kbps avg) | **~0.28 MB** | Storing long clips on limited flash |

---

## 4. How to Generate the Test Files

A Python script is available in your workspace at [compress_audio.py](file:///d:/Git_forestChirp/sound_raw/compress_audio.py). 

To run it and generate the MP3 files:
1. Open a terminal in the root directory `d:\Git_forestChirp`.
2. Activate your virtual environment and run the script:
   ```powershell
   .venv\Scripts\python.exe sound_raw/compress_audio.py
   ```
   *(Note: This script uses `ffmpeg`. If you don't have it installed on Windows, you can install it using `winget install Gyan.FFmpeg`.)*

3. The script will output the compressed files into the folder [sound_raw/compressed_test/](file:///d:/Git_forestChirp/sound_raw/compressed_test) and print a markdown results table with the exact file sizes. You can then open this directory and listen to the files side-by-side to make your subjective quality judgements!

# Subjective judgement
Sample rate (at 320k bit rate):
* 11 kHz: Dull and muffled
* 22 kHz: Passable, muffled high-end
* 32 kHz: Good
* 44 kHz: Clear, cannot tell the difference from 32 kHz

Constant Bit Rates, Stereo 44.1 kHz (kbps):
* 320: Great
* 256: Great
* 192: Good, probably on par with song source
* 128: Ok
*  96: Sound artefacts in music
*  64: Terrible

Constant Bit Rates, Mono 44.1 kHz (kbps):
* 320: Clear, no difference from 256
* 256: Clear, no difference from 192
* 192: Clear, good
* 128: Good
*  96: OK
*  64: Passable

Variable Bit Rates, Mono & Stereo (at 44k):
* V9: Terrible, cellphone quality. Good lows though.
* V7: Small audio artefacts
* V5: Good, tiny audio artefacts
* V4: Great
* V3: Great
* V2: Great

Variable Bit Rates, Mono & Stereo (at 32k):
* V9: Terrible, cellphone quality. Good lows though.
* V7: Small audio artefacts
* V5: Good, tiny audio artefacts
* V4: Great
* V3: Great
* V2: Great

## Size examples for great quality formats:
* Mono WAV @ 44 kHz:     2.76 MB/min (357 kbps)
* Stereo WAV @ 44 kHz:   5.5  MB/min (705 kbps)
* Stereo WAV @ 44 kHz:  10.4  MB/min (1411 kbps)
* Mono V4 @ 44 kHz :     0.64 MB/min (89.9 kbps)
* Mono V4 @ 32 kHz :     0.56 MB/min (78.4 kbps)
* Stereo V4 @ 32 kHz : 	 0.61 MB/min (85.7 kbps)
* Stereo V4 @ 44 kHz : 	 0.71 MB/min (98.8 kbps)
* Stereo/mono 192 kbps:  1.38 MB/min


## Objective results:

![audio_compression_chart](audio_compression_chart.png)

[Audio Compression Dashboard](audio_compression_dashboard.html)

================================================================================
AUDIO COMPRESSION RESULTS TABLE
================================================================================
| Test Category | Filename | Sample Rate | Channels | Mode | Bitrate Setting | Size (MB / min) | Status |
|---|---|---|---|---|---|---|---|
| mono_vs_stereo | mono_vs_stereo_trapeze_mono_44k_128k_cbr.mp3 | 44.100 kHz | mono | CBR | 128k | 0.920 MB | Success |
| mono_vs_stereo | mono_vs_stereo_trapeze_stereo_44k_128k_cbr.mp3 | 44.100 kHz | stereo | CBR | 128k | 0.920 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_44k_320k_cbr.mp3 | 44.100 kHz | mono | CBR | 320k | 2.300 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_32k_320k_cbr.mp3 | 32.000 kHz | mono | CBR | 320k | 2.300 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_22k_320k_cbr.mp3 | 22.050 kHz | mono | CBR | 320k | 1.150 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_11k_320k_cbr.mp3 | 11.025 kHz | mono | CBR | 320k | 0.461 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_64k_cbr.mp3 | 44.100 kHz | mono | CBR | 64k | 0.460 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_96k_cbr.mp3 | 44.100 kHz | mono | CBR | 96k | 0.690 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_128k_cbr.mp3 | 44.100 kHz | mono | CBR | 128k | 0.920 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_192k_cbr.mp3 | 44.100 kHz | mono | CBR | 192k | 1.380 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_256k_cbr.mp3 | 44.100 kHz | mono | CBR | 256k | 1.840 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_320k_cbr.mp3 | 44.100 kHz | mono | CBR | 320k | 2.300 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V9_vbr.mp3 | 44.100 kHz | mono | VBR | V9 | 0.303 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V7_vbr.mp3 | 44.100 kHz | mono | VBR | V7 | 0.458 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V5_vbr.mp3 | 44.100 kHz | mono | VBR | V5 | 0.566 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V3_vbr.mp3 | 44.100 kHz | mono | VBR | V3 | 0.714 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V2_vbr.mp3 | 44.100 kHz | mono | VBR | V2 | 0.759 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V9_vbr.mp3 | 44.100 kHz | stereo | VBR | V9 | 0.335 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V7_vbr.mp3 | 44.100 kHz | stereo | VBR | V7 | 0.491 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V5_vbr.mp3 | 44.100 kHz | stereo | VBR | V5 | 0.603 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V3_vbr.mp3 | 44.100 kHz | stereo | VBR | V3 | 0.803 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V2_vbr.mp3 | 44.100 kHz | stereo | VBR | V2 | 0.877 MB | Success |
================================================================================

## Data Visualization & Dashboard

To help you visualize this data and compare trends (such as the linear scaling of CBR vs. the curve of VBR), the following tools have been added to your test directory:

### 1. Interactive HTML Dashboard
Open the [audio_compression_dashboard.html](file:///d:/Git_forestChirp/sound_raw/mp3-test/audio_compression_dashboard.html) file directly in your web browser. 
It uses **Chart.js** to draw a beautiful, interactive scatter/line graph:
* Hover over any data point to see the exact file size (MB/min) and average effective bitrate.
* Click on items in the legend to toggle/filter specific series (e.g. hide CBR to zoom in on the VBR curves).

### 2. Static Matplotlib Plot
If you prefer a static graph, you can run the python plotting script [plot_results.py](file:///d:/Git_forestChirp/sound_raw/mp3-test/plot_results.py):
```powershell
.venv\Scripts\python.exe sound_raw/mp3-test/plot_results.py
```
This generates:
* A high-resolution PNG: [audio_compression_chart.png](file:///d:/Git_forestChirp/sound_raw/mp3-test/audio_compression_chart.png)
* A vector-based SVG: [audio_compression_chart.svg](file:///d:/Git_forestChirp/sound_raw/mp3-test/audio_compression_chart.svg)


================================================================================
AUDIO COMPRESSION RESULTS TABLE
================================================================================
| Test Category | Filename | Sample Rate | Channels | Mode | Bitrate Setting | Size (MB / min) | Status |
|---|---|---|---|---|---|---|---|
| sample_rate_mono | sample_rate_mono_trapeze_mono_44k_192k_cbr.mp3 | 44.100 kHz | mono | CBR | 192k | 1.380 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_32k_192k_cbr.mp3 | 32.000 kHz | mono | CBR | 192k | 1.380 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_22k_192k_cbr.mp3 | 22.050 kHz | mono | CBR | 192k | 1.150 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_11k_192k_cbr.mp3 | 11.025 kHz | mono | CBR | 192k | 0.461 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_64k_cbr.mp3 | 44.100 kHz | mono | CBR | 64k | 0.460 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_96k_cbr.mp3 | 44.100 kHz | mono | CBR | 96k | 0.690 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_128k_cbr.mp3 | 44.100 kHz | mono | CBR | 128k | 0.920 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_192k_cbr.mp3 | 44.100 kHz | mono | CBR | 192k | 1.380 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_256k_cbr.mp3 | 44.100 kHz | mono | CBR | 256k | 1.840 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_44k_320k_cbr.mp3 | 44.100 kHz | mono | CBR | 320k | 2.300 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_44k_64k_cbr.mp3 | 44.100 kHz | stereo | CBR | 64k | 0.460 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_44k_96k_cbr.mp3 | 44.100 kHz | stereo | CBR | 96k | 0.690 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_44k_128k_cbr.mp3 | 44.100 kHz | stereo | CBR | 128k | 0.920 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_44k_192k_cbr.mp3 | 44.100 kHz | stereo | CBR | 192k | 1.380 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_44k_256k_cbr.mp3 | 44.100 kHz | stereo | CBR | 256k | 1.840 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_44k_320k_cbr.mp3 | 44.100 kHz | stereo | CBR | 320k | 2.300 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V9_vbr.mp3 | 44.100 kHz | mono | VBR | V9 | 0.303 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V7_vbr.mp3 | 44.100 kHz | mono | VBR | V7 | 0.458 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V5_vbr.mp3 | 44.100 kHz | mono | VBR | V5 | 0.566 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V4_vbr.mp3 | 44.100 kHz | mono | VBR | V4 | 0.643 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V3_vbr.mp3 | 44.100 kHz | mono | VBR | V3 | 0.714 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_44k_V2_vbr.mp3 | 44.100 kHz | mono | VBR | V2 | 0.759 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V9_vbr.mp3 | 44.100 kHz | stereo | VBR | V9 | 0.335 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V7_vbr.mp3 | 44.100 kHz | stereo | VBR | V7 | 0.491 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V5_vbr.mp3 | 44.100 kHz | stereo | VBR | V5 | 0.603 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V4_vbr.mp3 | 44.100 kHz | stereo | VBR | V4 | 0.707 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V3_vbr.mp3 | 44.100 kHz | stereo | VBR | V3 | 0.803 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_44k_V2_vbr.mp3 | 44.100 kHz | stereo | VBR | V2 | 0.877 MB | Success |
================================================================================

================================================================================
AUDIO COMPRESSION RESULTS TABLE
================================================================================
| Test Category | Filename | Sample Rate | Channels | Mode | Bitrate Setting | Size (MB / min) | Status |
|---|---|---|---|---|---|---|---|
| sample_rate_mono | sample_rate_mono_trapeze_mono_44k_192k_cbr.mp3 | 44.100 kHz | mono | CBR | 192k | 1.380 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_32k_192k_cbr.mp3 | 32.000 kHz | mono | CBR | 192k | 1.380 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_22k_192k_cbr.mp3 | 22.050 kHz | mono | CBR | 192k | 1.150 MB | Success |
| sample_rate_mono | sample_rate_mono_trapeze_mono_11k_192k_cbr.mp3 | 11.025 kHz | mono | CBR | 192k | 0.461 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_32k_64k_cbr.mp3 | 32.000 kHz | mono | CBR | 64k | 0.460 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_32k_96k_cbr.mp3 | 32.000 kHz | mono | CBR | 96k | 0.690 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_32k_128k_cbr.mp3 | 32.000 kHz | mono | CBR | 128k | 0.920 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_32k_192k_cbr.mp3 | 32.000 kHz | mono | CBR | 192k | 1.380 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_32k_256k_cbr.mp3 | 32.000 kHz | mono | CBR | 256k | 1.840 MB | Success |
| bit_rate_mono | bit_rate_mono_trapeze_mono_32k_320k_cbr.mp3 | 32.000 kHz | mono | CBR | 320k | 2.300 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_32k_64k_cbr.mp3 | 32.000 kHz | stereo | CBR | 64k | 0.460 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_32k_96k_cbr.mp3 | 32.000 kHz | stereo | CBR | 96k | 0.690 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_32k_128k_cbr.mp3 | 32.000 kHz | stereo | CBR | 128k | 0.920 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_32k_192k_cbr.mp3 | 32.000 kHz | stereo | CBR | 192k | 1.380 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_32k_256k_cbr.mp3 | 32.000 kHz | stereo | CBR | 256k | 1.840 MB | Success |
| bit_rate_stereo | bit_rate_stereo_trapeze_stereo_32k_320k_cbr.mp3 | 32.000 kHz | stereo | CBR | 320k | 2.300 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_32k_V9_vbr.mp3 | 32.000 kHz | mono | VBR | V9 | 0.258 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_32k_V7_vbr.mp3 | 32.000 kHz | mono | VBR | V7 | 0.402 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_32k_V5_vbr.mp3 | 32.000 kHz | mono | VBR | V5 | 0.486 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_32k_V4_vbr.mp3 | 32.000 kHz | mono | VBR | V4 | 0.561 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_32k_V3_vbr.mp3 | 32.000 kHz | mono | VBR | V3 | 0.626 MB | Success |
| vbr_mono | vbr_mono_trapeze_mono_32k_V2_vbr.mp3 | 32.000 kHz | mono | VBR | V2 | 0.666 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_32k_V9_vbr.mp3 | 32.000 kHz | stereo | VBR | V9 | 0.281 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_32k_V7_vbr.mp3 | 32.000 kHz | stereo | VBR | V7 | 0.425 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_32k_V5_vbr.mp3 | 32.000 kHz | stereo | VBR | V5 | 0.514 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_32k_V4_vbr.mp3 | 32.000 kHz | stereo | VBR | V4 | 0.613 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_32k_V3_vbr.mp3 | 32.000 kHz | stereo | VBR | V3 | 0.701 MB | Success |
| vbr_stereo | vbr_stereo_trapeze_stereo_32k_V2_vbr.mp3 | 32.000 kHz | stereo | VBR | V2 | 0.768 MB | Success |
================================================================================