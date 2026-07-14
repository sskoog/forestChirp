import serial
import time

port = "COM13"
baud = 115200

print(f"--- MONITORING CLOCK SCALING ON {port} ---")
try:
    ser = serial.Serial(port, baud, timeout=1)
except Exception as e:
    print(f"Error opening port: {e}")
    exit(1)

# Reset Node D via RTS/DTR toggle
print("Resetting Node D...")
ser.setDTR(False)
ser.setRTS(True)
time.sleep(0.1)
ser.setDTR(True)
ser.setRTS(False)
ser.close() # Close immediately to prevent driver detachment error

print("Waiting 4 seconds for USB driver re-enumeration...")
time.sleep(4.0)

# Re-open serial port
try:
    ser = serial.Serial(port, baud, timeout=1)
    print("Serial port re-opened successfully. Monitoring logs...")
except Exception as e:
    print(f"Error re-opening port: {e}")
    exit(1)

start_time = time.time()
boot_ok = False
idle_ok = False

while time.time() - start_time < 75:
    line = ser.readline()
    if line:
        try:
            decoded = line.decode('utf-8', errors='ignore').strip()
            print(f"[Node D] {decoded}")
            if "Node D initialized CPU clock at 240 MHz" in decoded:
                boot_ok = True
                print(">> Captured: Booted at 240 MHz!")
            if "Node D set CPU clock to 80 MHz (IDLE)" in decoded:
                idle_ok = True
                print(">> Captured: Entered IDLE mode, clock scaled to 80 MHz!")
                break
        except Exception as e:
            pass

ser.close()

if idle_ok:
    print("\n--- CLOCK SCALING TEST: SUCCESS ---")
    exit(0)
else:
    print(f"\n--- CLOCK SCALING TEST: FAILED (Idle: {idle_ok}) ---")
    exit(1)
