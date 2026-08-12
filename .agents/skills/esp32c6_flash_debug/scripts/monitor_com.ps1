# ESP32-C6 Serial Telemetry Monitor Script
param (
    [string]$ComPort = "COM20",
    [int]$BaudRate = 115200,
    [int]$DurationSeconds = 5
)

$PythonExe = "C:\Users\stefa\OneDrive\Documents\ESP\.esptools\python_env\idf5.2_py3.11_env\Scripts\python.exe"

Write-Host "=== Monitoring Serial Output on $ComPort ($BaudRate baud, $DurationSeconds seconds) ===" -ForegroundColor Cyan

$Code = @"
import serial, time
try:
    s = serial.Serial('$ComPort', $BaudRate, timeout=1)
    t_end = time.time() + $DurationSeconds
    while time.time() < t_end:
        line = s.readline()
        if line:
            print(line.decode('utf-8', errors='ignore'), end='')
    s.close()
except Exception as e:
    print(f'Serial Error: {e}')
"@

& $PythonExe -c $Code
