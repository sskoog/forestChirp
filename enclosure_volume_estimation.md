# Visaton FR 8 WP Enclosure Volume & Pipe Length Estimation

This report estimates the required enclosure volume and equivalent pipe lengths for the **Visaton FR 8 WP** waterproof speaker drivers, mounted in standard **75 mm diameter** plastic wastewater pipes (PP/PE). 

This version includes the physical volume occupied by the batteries and electronics (ESP32-S3, LoRa, DC/DC buck converter, PCM5102A DAC, TPA3118 amplifier, and push button) mounted inside the enclosures for environmental protection.

---

## 1. Component Volumes & Displacement

### Driver Parameters
According to official Visaton specifications, both the 4 Ohm and 8 Ohm variants of the **Visaton FR 8 WP** share identical Thiele-Small (T/S) parameters:
*   **Resonance Frequency (Fs):** 158 Hz
*   **Equivalent Volume (Vas):** 0.4 liters (400 cm³)
*   **Total Q-factor (Qts):** 0.88
*   **Mounting Cutout Diameter:** 74 mm
*   **Outer Flange Diameter:** 90 mm
*   **Mounting Depth:** 37 mm
*   **Driver Volume Displacement (V_driver):** ~0.06 liters (60 cm³) per speaker

### Electronics & Battery Volume
All active electronic components are housed inside the pipe enclosure. The physical volume occupied by these elements is calculated as follows:

1.  **3S 18650 Battery Holder:** 65 x 26 x 93 mm = 157.17 cm³ ≈ **0.157 liters**
2.  **XIAO ESP32-S3 + LoRa Module:** 21 x 18 x 12 mm = 4.54 cm³ ≈ **0.005 liters**
3.  **DC/DC Buck Converter:** (estimated same as ESP) ≈ **0.005 liters**
4.  **PCM5102A I2S DAC Module:** (estimated same as ESP) ≈ **0.005 liters**
5.  **12mm UI Push Button:** 12 mm diameter, 20 mm depth = 2.26 cm³ ≈ **0.002 liters**
6.  **TPA3118 Amp Module & Wiring Allowance:** An allowance of **0.006 liters** (6 cm³) is added for the amplifier PCB and internal hookup wiring.

*   **Total Electronics Displacement (V_elec):** 0.157 + 0.005 + 0.005 + 0.005 + 0.002 + 0.006 = **0.180 liters** (180 cm³)

---

## 2. Pipe Geometry Calculations

Standard 75 mm outer diameter (OD) plastic wastewater pipes (e.g., from Biltema) have two common wall thicknesses:

### Case A: Standard PP Pipe (EN 1451)
*   **Outer Diameter:** 75.0 mm
*   **Wall Thickness:** 2.6 mm
*   **Internal Diameter (Di):** 75.0 - (2 * 2.6) = 69.8 mm (6.98 cm)
*   **Cross-Sectional Area (A):** pi * (Di / 2)^2 ≈ 38.26 cm² (0.3826 dm²)
*   **Length per Liter of Volume:** ≈ **26.1 cm / liter**

### Case B: Thin-Walled Pipe (PP/PVC)
*   **Outer Diameter:** 75.0 mm
*   **Wall Thickness:** 1.8 mm
*   **Internal Diameter (Di):** 75.0 - (2 * 1.8) = 71.4 mm (7.14 cm)
*   **Cross-Sectional Area (A):** pi * (Di / 2)^2 ≈ 40.04 cm² (0.4004 dm²)
*   **Length per Liter of Volume:** ≈ **25.0 cm / liter**

---

## 3. Enclosure Volume & Pipe Length Alignment Tables

The physical pipe volume must accommodate the net air volume (Vb), the physical volume displaced by the speaker driver(s) (V_driver), and the electronics volume (V_elec):
```
V_physical_needed = Vb + V_driver + V_elec
```

Using V_eff = 1.15 * Vb (15% volume boost from polyester wool stuffing), we calculate the system Q-factor (Qtc) and resonance frequency (Fc):
```
Qtc = Qts * sqrt(1 + (Vas / V_eff))
Fc = Fs * sqrt(1 + (Vas / V_eff))
```

### Variant 1: Single 4 Ohm Speaker
*   Vas = 0.4 L
*   V_driver = 0.06 L
*   V_elec = 0.18 L
*   **Total Displacement Volume:** 0.24 L

| Net Volume Vb (L) | Virtual Volume V_eff (L) | System Qtc | System Resonance Fc (Hz) | Total Physical Volume (L) | Pipe Length (Case A - 2.6mm wall) | Pipe Length (Case B - 1.8mm wall) |
|---|---|---|---|---|---|---|
| **0.40** | 0.46 | 1.20 | 216 Hz | 0.64 L | 16.7 cm | 16.0 cm |
| **0.50** | 0.58 | 1.15 | 206 Hz | 0.74 L | 19.3 cm | 18.5 cm |
| **0.60** | 0.69 | 1.11 | 199 Hz | 0.84 L | 22.0 cm | 21.0 cm |
| **0.80** | 0.92 | 1.05 | 189 Hz | 1.04 L | 27.2 cm | 26.0 cm |
| **1.00** | 1.15 | 1.02 | 183 Hz | 1.24 L | 32.4 cm | 31.0 cm |
| **1.20** | 1.38 | 1.00 | 179 Hz | 1.44 L | 37.6 cm | 36.0 cm |

---

### Variant 2: Two 8 Ohm Speakers (Electric Parallel in a Shared Chamber)
For the dual-driver configuration, both drivers are mounted in a single common, unpartitioned pipe chamber and share the same internal air volume.

*   Vas_total = 2 * Vas = 0.8 L
*   V_driver_total = 2 * V_driver = 0.12 L
*   V_elec = 0.18 L
*   **Total Displacement Volume:** 0.30 L

| Net Volume Vb (L) | Virtual Volume V_eff (L) | System Qtc | System Resonance Fc (Hz) | Total Physical Volume (L) | Pipe Length (Case A - 2.6mm wall) | Pipe Length (Case B - 1.8mm wall) |
|---|---|---|---|---|---|---|
| **0.80** | 0.92 | 1.20 | 216 Hz | 1.10 L | 28.7 cm | 27.5 cm |
| **1.00** | 1.15 | 1.15 | 206 Hz | 1.30 L | 34.0 cm | 32.5 cm |
| **1.20** | 1.38 | 1.11 | 199 Hz | 1.50 L | 39.2 cm | 37.5 cm |
| **1.60** | 1.84 | 1.05 | 189 Hz | 1.90 L | 49.7 cm | 47.5 cm |
| **2.00** | 2.30 | 1.02 | 183 Hz | 2.30 L | 60.1 cm | 57.5 cm |

---

## 4. Design Recommendations

### 1. Recommended Pipe Lengths (Including Electronics & Push Button)
*   **Single-Driver System (4 Ohm):**
    *   Target a net volume of Vb = 0.8 L.
    *   This requires a total pipe length of **27 cm** (Case A, 2.6mm wall) or **26 cm** (Case B, 1.8mm wall).
*   **Dual-Driver System (8 Ohm) - Shared Chamber:**
    *   Target a net volume of Vb = 1.6 L.
    *   This requires a total pipe length of **50 cm** (Case A) or **48 cm** (Case B).

> [!NOTE]
> Standard pipe components like bends, couplers, and sockets also contribute to internal volume. For example, a single standard 87° bend (75 mm) has a centerline length of about 15 cm, representing approximately 0.57 L of volume. When using bends, you can reduce the length of the straight pipe section accordingly.

### 2. High-Pass Filter (HPF) Frequency
*   Keep the cutoff frequency of the high-pass filter at **180 Hz - 200 Hz** to maximize driver protection and battery runtime.

### 3. Damping Material Stuffing Guideline
*   Stuff the pipes with polyester wool (Visaton 5070) with a density of about **12 to 15 g/liter**.
*   Avoid over-stuffing or compressing the wool too tightly, as this reduces its volume-expanding properties. The wool should fill the pipe loosely, preventing internal standing waves without pressing hard against the driver cones.

### 4. Mounting & Sealing Guidelines (PP & EPDM)
Since Polypropylene (PP) and EPDM rubber are Low Surface Energy (LSE) materials, standard adhesives (like regular EVA hot glue or standard epoxies) will fail to bond and peel off over time due to weather and speaker vibrations. To ensure a permanent, airtight, and weather-resistant seal:

*   **Avoid:** Standard hardware-store hot glue. It does not stick to PP/EPDM and will peel off easily under outdoor thermal cycling and audio vibrations.
*   **Recommended Sealants:**
    *   **Polyurethane Marine Sealant (Recommended):** Use **Sikaflex-291** or **3M Marine Adhesive Sealant 5200 (or 4200)**. These stay flexible, absorb speaker vibration, and act as a durable custom rubber gasket.
    *   **LSE Cyanoacrylate:** Use a specialized plastics bonding kit (like **Loctite Plastics Bonding System**) that includes an LSE activator primer pen to enable super glue to chemically bond PP.
*   **Surface Preparation:**
    *   Meticulously clean the PP pipe rim and speaker flange with **Isopropyl Alcohol (IPA)** to remove manufacturing mold-release oils. Do not use acetone.
    *   Lightly sand the bonding surfaces with **120-grit sandpaper** to create mechanical "teeth" for the sealant to grip.
*   **Assembly Tip:** The Visaton FR 8 WP has a 90 mm outer flange that overlaps the 75 mm pipe socket rim. Apply a continuous bead of polyurethane sealant around the rim, press the speaker flange down onto it, and secure it mechanically (e.g., using small stainless steel self-tapping screws pre-drilled into the PP pipe edge) to provide structural strength, letting the sealant act as the gasket.
