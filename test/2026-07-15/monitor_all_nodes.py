import serial
import time
import threading

ports = ['COM10', 'COM11', 'COM12', 'COM13']
names = {
    'COM10': 'Node A (Master)',
    'COM11': 'Node B (Slave)',
    'COM12': 'Node C (Slave)',
    'COM13': 'Node D (Slave)'
}
threads = []
running = True

def read_serial(port):
    global running
    try:
        ser = serial.Serial(port, 115200, timeout=1)
        ser.reset_input_buffer()
        print(f"[Monitor] Opened {names[port]} ({port}) successfully.")
    except Exception as e:
        print(f"[Monitor] Error on {port}: {e}")
        return

    while running:
        if ser.in_waiting:
            try:
                line = ser.readline().decode('utf-8', errors='ignore').strip()
                if line:
                    print(f"[{names[port]}] {line}")
            except Exception as e:
                print(f"[Monitor] Error reading {port}: {e}")
                break
        time.sleep(0.01)
    ser.close()

if __name__ == '__main__':
    for port in ports:
        t = threading.Thread(target=read_serial, args=(port,))
        t.daemon = True
        t.start()
        threads.append(t)

    print("[Monitor] Logging all nodes for 15 seconds...")
    try:
        time.sleep(15)
    except KeyboardInterrupt:
        pass
    print("[Monitor] Stopping monitor...")
    running = False
    time.sleep(0.5)
