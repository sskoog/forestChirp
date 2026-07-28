---
name: Parallel Compiling, Flashing, and Filesystem Uploading
description: Reusable workflow and script templates to concurrently build, flash, and upload LittleFS/SPIFFS filesystem data to multiple ESP32-S3 hardware nodes over multiple COM ports in parallel.
---

# Parallel Compiling, Flashing, and Filesystem Uploading Skill

This skill provides a robust, parallelized workflow and automation templates to concurrently build PlatformIO environments, flash target ESP32-S3 devices, and upload LittleFS/SPIFFS file system data over multiple COM ports without port collisions or sequential blocking.

## Core Challenges with Sequential Flashing
1. **USB COM Port Re-enumeration Delay**: After a firmware upload completes, the ESP32-S3 native USB CDC controller performs a hard reset, causing its virtual COM port to disconnect and take 2-4 seconds to re-register on Windows. Rapidly chaining uploads sequentially results in `Could not open COMx` errors because the port is temporarily absent.
2. **CPU-Intensive PlatformIO Compiles**: Compiling multiple target environments sequentially takes minutes, whereas modern multi-core host systems can compile them concurrently in background threads.

## Recommended Workflow

### 1. Identify Connected COM Ports
Before kicking off parallel operations, list available serial devices to ensure all nodes are connected and mapped correctly:
```powershell
[System.IO.Ports.SerialPort]::GetPortNames()
```

### 2. Close Active Serial Monitors
Lingering serial monitors or IDE terminals on the target COM ports will lock the serial handles and cause upload failures. Free them before flashing:
```powershell
Get-CimInstance Win32_Process -Filter "CommandLine LIKE '%device monitor%'" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
```

### 3. Run Parallel Flash Script
To flash multiple nodes simultaneously, spawn detached background PowerShell processes (`Start-Process`) that execute the compile/upload pipeline independently. Standard output is redirected to unique log files so progression can be monitored.

Use the reusable template helper script: [parallel_flash.ps1](file:///c:/Git_forestChirp/.agents/skills/parallel_flashing/scripts/parallel_flash.ps1)

---

## Helper Scripts

The supporting scripts are located in this skill's `scripts/` directory:
- [parallel_flash.ps1](file:///c:/Git_forestChirp/.agents/skills/parallel_flashing/scripts/parallel_flash.ps1)
