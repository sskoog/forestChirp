---
name: Serial Monitor and Interactive Debugging
description: Helper skill for monitoring dual-node Serial consoles (Master and Slave), resetting ESP32-S3 devices, and triggering interactive test triggers via COM ports.
---

# Serial Monitor & Interactive Debugging Skill

This skill provides a reusable workflow and script templates to concurrently read, reset, and interact with Seeed Studio XIAO ESP32-S3 nodes (COM10 for Master, COM13 for Slave) without causing port collisions or permission errors.

## Recommended Workflow

### 1. Identify active COM ports
Always list COM ports with descriptions first using:
```bash
python -c "import serial.tools.list_ports; [print(p.device, p.description) for p in serial.tools.list_ports.comports()]"
```

### 2. Terminate lingering Python serial tasks
On Windows, pySerial handles can get locked in lingering background processes. Clear them before flashing or initiating new logs:
# Targeted shutdown of PlatformIO serial monitors (prevents killing target toolchains/compilers):
Get-CimInstance Win32_Process -Filter "CommandLine LIKE '%device monitor%'" | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
```

### 3. Reset the node programmatically (USB CDC)
ESP32-S3 native USB CDC ports will crash/disconnect on reset. Close the port immediately after toggling DTR/RTS and poll to re-open it once the bootloader re-initializes.

### 4. Interactive Simulation
Instead of physical interaction, send commands to the Master's open serial port connection (e.g., `p\n` to trigger button click events) to automate verification tests.

## Helper Scripts

The supporting scripts are located in this skill's `scripts/` directory:
- [monitor_nodes.py](file:///.agents/skills/serial_monitor/scripts/monitor_nodes.py)
- [test_pot2_delay.py](file:///.agents/skills/serial_monitor/scripts/test_pot2_delay.py)
