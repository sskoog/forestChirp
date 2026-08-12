---
name: ESP32-C6 Flashing and Serial Debugging
description: Environment-specific workflow, build commands, and PowerShell scripts for compiling, flashing, and monitoring ESP32-C6 hardware nodes via USB Serial JTAG COM ports on this machine.
---

# ESP32-C6 Flashing and Serial Debugging Skill

This skill provides host-tailored workflows, build environment paths, and PowerShell scripts to reliably compile ESP-IDF firmware, flash ESP32-C6 (8 MB Flash) microcontrollers over USB Serial JTAG COM ports, manage Windows port re-enumeration, and capture serial diagnostics without port collisions.

---

## Environment Specifications (Host Setup)

| Environment Item | Path / Value |
| :--- | :--- |
| **ESP-IDF Root Directory** | `C:\Users\stefa\OneDrive\Documents\ESP\v5.2\esp-idf` |
| **ESP Tools Path** | `C:\Users\stefa\OneDrive\Documents\ESP\.esptools` |
| **Python Environment** | `C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe` |
| **RISC-V Toolchain** | `C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\riscv32-esp-elf\esp-13.2.0_20230928\riscv32-esp-elf\bin` |
| **CMake Executable** | `C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\cmake\3.24.0\bin` |
| **Ninja Executable** | `C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\ninja\1.11.1` |
| **Default Target COM Port** | `COM20` (USB Serial JTAG Virtual COM Port) |

---

## 1. Environment Export & Firmware Build Pipeline

To execute `idf.py build` cleanly from PowerShell without reliance on system-wide PATH environment variables, execute the following script block:

```powershell
$env:IDF_TOOLS_PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools"
$env:IDF_PYTHON_ENV_PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env"
$env:PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\riscv32-esp-elf\esp-13.2.0_20230928\riscv32-esp-elf\bin;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\cmake\3.24.0\bin;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\ninja\1.11.1;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts;" + $env:PATH
& "C:\Users\stefa\OneDrive\Documents\ESP\v5.2\esp-idf\export.ps1"
& "C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe" "C:\Users\stefa\OneDrive\Documents\ESP\v5.2\esp-idf\tools\idf.py" build
```

---

## 2. Serial Port Management & Pre-Flash Check

Before attempting to flash, ensure no background serial monitors or active Python scripts are locking the target COM port handle (`PermissionError(13, 'Access is denied.')`).

### A. List Active COM Ports
```powershell
& "C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe" -c "import serial.tools.list_ports; print([p.device + ' - ' + p.description for p in serial.tools.list_ports.comports()])"
```

### B. Handle USB Re-Enumeration Delay
When the onboard USB Serial JTAG controller resets during flashing, Windows unbinds and re-binds the virtual COM port.
- Allow **3 seconds** after reset before attempting to reopen serial connections.
- Always use `--before default_reset` and `--connect-attempts 10` in `esptool.py`.

---

## 3. Flashing Firmware to ESP32-C6 (COM20 / Custom 8MB Partition Table)

To write bootloader, partition table, OTA data, and application binary to the target ESP32-C6:

```powershell
$env:IDF_TOOLS_PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools"
$env:IDF_PYTHON_ENV_PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env"
$env:PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\riscv32-esp-elf\esp-13.2.0_20230928\riscv32-esp-elf\bin;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\cmake\3.24.0\bin;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\ninja\1.11.1;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts;" + $env:PATH

& "C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe" -m esptool --chip esp32c6 -p COM20 -b 115200 --before default_reset --connect-attempts 10 write_flash --flash_mode dio --flash_size 8MB --flash_freq 80m 0x0 build\bootloader\bootloader.bin 0x8000 build\partition_table\partition-table.bin 0xd000 build\ota_data_initial.bin 0x10000 build\esp32c6_ble_audio_receiver.bin
```

---

## 4. Serial Diagnostics & Telemetry Monitoring

To capture real-time 2 Hz telemetry diagnostic logs over the USB Virtual Serial port:

```powershell
$env:IDF_PYTHON_ENV_PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env"
& "C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe" -c "import serial, time; s = serial.Serial('COM20', 115200, timeout=1); t_end = time.time() + 5; [print(line.decode('utf-8', errors='ignore'), end='') for line in iter(s.readline, b'') if time.time() < t_end]; s.close()"
```

---

## Helper Scripts

Supporting automation scripts are located in this skill's `scripts/` directory:
- [build_and_flash.ps1](file:///c:/Git_forestChirp/.agents/skills/esp32c6_flash_debug/scripts/build_and_flash.ps1)
- [monitor_com.ps1](file:///c:/Git_forestChirp/.agents/skills/esp32c6_flash_debug/scripts/monitor_com.ps1)
