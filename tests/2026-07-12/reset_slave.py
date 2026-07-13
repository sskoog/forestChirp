import serial
import time

port = 'COM13'
print(f"[Python] Connecting to {port} for reset...")
try:
    ser = serial.Serial(port, 115200)
    ser.dtr = False
    ser.rts = True
    time.sleep(0.1)
    ser.rts = False
    time.sleep(0.1)
    ser.close()
    print("[Python] Reset line toggled. Waiting for port to re-appear...")
except Exception as e:
    print(f"[Python] Initial connection failed: {e}. Trying to re-connect directly...")

time.sleep(1.0)
ser = None
for attempt in range(20):
    try:
        ser = serial.Serial(port, 115200, timeout=1)
        print(f"[Python] Reconnected to {port} successfully.")
        break
    except Exception:
        time.sleep(0.5)

if ser is None:
    print("[Python] Error: Could not reconnect to port!")
    exit(1)

print("[Python] Monitoring console output for 15 seconds...")
start = time.time()
while time.time() - start < 15:
    try:
        if ser.in_waiting:
            line = ser.readline().decode('utf-8', errors='ignore')
            print(f"[Slave] {line}", end='')
    except Exception as e:
        print(f"\n[Python] Error reading serial: {e}")
        break
    time.sleep(0.01)
ser.close()
