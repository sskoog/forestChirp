import serial
import time

def test_online():
    import os
    os.system("taskkill /F /IM pio.exe 2>nul")
    os.system("taskkill /F /IM python.exe /FI \"WINDOWTITLE eq PlatformIO*\" 2>nul")
    time.sleep(1)

    print("[Test] Opening Master Node A (COM10)...")
    ser = serial.Serial("COM10", 115200, timeout=0.1)
    
    print("[Test] Waiting 8 seconds for active sync requests to mark targets online...")
    start = time.time()
    while time.time() - start < 8.0:
        line = ser.readline()
        if line:
            decoded = line.decode('utf-8', errors='ignore').strip()
            print(f"  {decoded}")

    print("\n[Test] Sending command 't 1' (Target Node B, which should now be online)...")
    ser.write(b"t 1\n")
    ser.flush()

    print("[Test] Reading Node A output for the next 3 seconds...")
    start = time.time()
    while time.time() - start < 3.0:
        line = ser.readline()
        if line:
            decoded = line.decode('utf-8', errors='ignore').strip()
            print(f"  {decoded}")

    ser.close()

if __name__ == "__main__":
    test_online()
