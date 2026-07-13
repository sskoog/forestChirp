import serial
import time
import threading

ports = ['COM10', 'COM13']
threads = []
running = True

def read_serial(port):
    global running
    try:
        ser = serial.Serial(port, 115200, timeout=1)
        ser.reset_input_buffer()
        print(f"[Python] Opened {port} successfully.")
    except Exception as e:
        print(f"[Python] Error on {port}: {e}")
        return

    while running:
        if ser.in_waiting:
            try:
                line = ser.readline().decode('utf-8', errors='ignore').strip()
                if line:
                    print(f"[{port}] {line}")
            except Exception as e:
                print(f"[Python] Error reading {port}: {e}")
                break
        time.sleep(0.01)
    ser.close()

for port in ports:
    t = threading.Thread(target=read_serial, args=(port,))
    t.start()
    threads.append(t)

try:
    while True:
        time.sleep(0.5)
except KeyboardInterrupt:
    print("[Python] Stopping monitor...")
    running = False
    for t in threads:
        t.join()
