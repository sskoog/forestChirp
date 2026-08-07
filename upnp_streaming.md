# UPnP/DLNA Streaming on ESP32-S3: Implementation Learnings

This document summarizes the architectures, design choices, and technical learnings gained from implementing a robust UPnP/DLNA Audio MediaRenderer on the Seeed Studio XIAO ESP32-S3.

---

## 1. SSDP Discovery & Unicast Replying

To make the ESP32 discoverable by standard casting controllers (e.g., Windows Media Player, Media Player Classic, BubbleUPnP), it must respond to SSDP M-SEARCH multicast UDP queries on port `1900`.

### Key Learnings:
- **Case-Insensitive Headers**: SSDP controllers use varying cases for HTTP headers (e.g., `ST:`, `st:`, `St:`). A case-insensitive header parser is mandatory.
- **Service Target (`ST`) Matching**: You must match and reply to the following search targets:
  - `urn:schemas-upnp-org:device:MediaRenderer:1`
  - `urn:schemas-upnp-org:service:AVTransport:1`
  - `urn:schemas-upnp-org:service:ConnectionManager:1`
  - `urn:schemas-upnp-org:service:RenderingControl:1`
  - The device's specific UDN (`uuid:...`)
- **Unicast Responses**: SSDP M-SEARCH queries must be responded to via unicast UDP replies sent back directly to the sender's remote IP and port.

---

## 2. DLNA Service Definitions

A MediaRenderer must advertise its capabilities and service endpoints in a root device description XML (`description.xml`).

### Key Services:
1. **`AVTransport`**:
   - Endpoint: `/AVTransport/control`
   - Actions: `SetAVTransportURI`, `Play`, `Stop`, `Pause`, `GetTransportInfo`, `GetMediaInfo`, `GetPositionInfo`, `GetDeviceCapabilities`, `GetTransportSettings`
   - Declaring actions in the SCPD (Service Control Point Definition) XML is required for Windows Media Player / MPC to activate their casting controls.
2. **`RenderingControl`**:
   - Endpoint: `/RenderingControl/control`
   - Actions: `GetVolume`, `SetVolume`, `GetMute`, `SetMute`
   - Casting apps request volume and mute levels immediately after discovering the device. Mocking these responses keeps the connection alive.
3. **`ConnectionManager`**:
   - Endpoint: `/ConnectionManager/control`
   - Actions: `GetProtocolInfo`
   - Inside the `<Sink>` response tag, you must advertise support for both standard MP3 and raw LPCM/WAV mime types:
     `http-get:*:audio/mpeg:DLNA.ORG_PN=MP3;...,http-get:*:audio/wav:DLNA.ORG_PN=LPCM;...`

---

## 3. Robust SOAP XML Parsing

Different casting controllers format their SOAP XML control requests differently. 

### XML Tag Parsing Resilience:
- **Namespaces**: Elements can include namespace prefixes (e.g., `<u:CurrentURI>` or `<AVTransport:CurrentURI>`).
- **Attributes**: Elements can contain inline attributes (e.g., `<CurrentURI xmlns="...">`).
- **Casing**: Element names may vary in casing depending on the controller.
- **Solution (`extractXmlTag`)**:
  A robust XML tag extraction helper must be used to perform case-insensitive searches, identify closing angle brackets, strip namespace prefixes, and resolve matching end tags dynamically:
  ```cpp
  static String extractXmlTag(const String& xml, String tagName);
  ```

---

## 4. Audio Streaming Performance & Buffer Management

Streaming audio over Wi-Fi directly to an I2S DAC on an ESP32-S3 requires careful memory and buffer configurations.

### 1. Handling Long Stream URLs
- Standard local playback tracks use small file paths (e.g., `/SYSTEM/welcome.mp3`).
- DLNA network stream URLs can exceed 100+ characters. Shared memory buffers (like `PlayRequest` structs) must be expanded from `64` bytes to at least `256` bytes to prevent URL truncation.

### 2. Format-Aware Decoder Routing
- Windows Media Player and BubbleUPnP can decode MP3 locally and cast raw **LPCM/WAV** streams (`/ffmpegpcmdecode/` format) instead of MP3s.
- The ESP32 must check the URL signature during initialization. If LPCM/WAV keyword patterns are detected, route the stream to `AudioGeneratorWAV`; otherwise, use `AudioGeneratorMP3`.
- The playback loop state checks must check the active state of both decoders:
  ```cpp
  success = isWav ? wavGen->isRunning() : mp3->isRunning();
  ```

### 3. Dynamic HTTP Buffering
- **LPCM/WAV Bitrate**: Raw LPCM consumes data much faster than MP3 (e.g., mono 44.1kHz 16-bit uses 88 KB/sec).
- **Buffer Allocation**: A tiny buffer (like 8 KB) starves in less than 100 milliseconds, causing buffer underruns and heavy audio distortion under minor Wi-Fi jitter.
- **Dynamic Sizes**: Allocate a larger buffer depending on the format:
  - **`32 KB`** for MP3 HTTP streams.
  - **`64 KB`** for high-bitrate LPCM/WAV streams.
  - This utilizes the ESP32-S3's internal SRAM (320 KB) to guarantee smooth, distortion-free playback.

### 4. CPU Clock Scaling
- Network traffic processing (TCP/IP stack in the background) combined with audio decoding runs hot.
- Scale the CPU clock frequency to the maximum speed of **`240 MHz`** (`CPU_FCK_HIGH`) during active DLNA streaming. This prevents CPU performance bottlenecks.
