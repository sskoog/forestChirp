# ESP32-C6 Automated Build and Flash Script
param (
    [string]$ComPort = "COM20",
    [string]$ProjectDir = "C:\Git_forestChirp\auracast_BT5.3\src"
)

$ErrorActionPreference = "Stop"

Write-Host "=== Setting up ESP-IDF Build Environment ===" -ForegroundColor Cyan
$env:IDF_TOOLS_PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools"
$env:IDF_PYTHON_ENV_PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env"
$env:PATH="C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\riscv32-esp-elf\esp-13.2.0_20230928\riscv32-esp-elf\bin;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\cmake\3.24.0\bin;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\tools\ninja\1.11.1;C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts;" + $env:PATH
& "C:\Users\stefa\OneDrive\Documents\ESP\v5.2\esp-idf\export.ps1"

Set-Location -Path $ProjectDir

Write-Host "=== Compiling ESP32-C6 Firmware (idf.py build) ===" -ForegroundColor Cyan
& "C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe" "C:\Users\stefa\OneDrive\Documents\ESP\v5.2\esp-idf\tools\idf.py" build

if ($LASTEXITCODE -ne 0) {
    Write-Error "Firmware build failed!"
    exit 1
}

Write-Host "=== Verifying Target COM Port ($ComPort) ===" -ForegroundColor Cyan
$ports = & "C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe" -c "import serial.tools.list_ports; print([p.device for p in serial.tools.list_ports.comports()])"
if ($ports -notcontains $ComPort) {
    Write-Host "Waiting 3 seconds for USB re-enumeration..." -ForegroundColor Yellow
    Start-Sleep -Seconds 3
}

Write-Host "=== Flashing Firmware to $ComPort via esptool ===" -ForegroundColor Green
& "C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe" -m esptool --chip esp32c6 -p $ComPort -b 115200 --before default_reset --connect-attempts 10 write_flash --flash_mode dio --flash_size 8MB --flash_freq 80m 0x0 build\bootloader\bootloader.bin 0x8000 build\partition_table\partition-table.bin 0xd000 build\ota_data_initial.bin 0x10000 build\esp32c6_ble_audio_receiver.bin

if ($LASTEXITCODE -eq 0) {
    Write-Host "=== Flashing Successful! Resetting ESP32-C6 ===" -ForegroundColor Green
} else {
    Write-Error "Flashing failed on port $ComPort"
}
