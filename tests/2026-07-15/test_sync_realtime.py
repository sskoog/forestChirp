import serial
import time
import threading

port_map = {
    "NODE_A": "COM10",
    "NODE_B": "COM11",
    "NODE_C": "COM12",
    "NODE_D": "COM13"
}

connections = {}
logs = {node: [] for node in port_map}
running = True

def read_serial(node):
    global running
    ser = connections[node]
    while running:
        try:
            if ser.in_waiting:
                line = ser.readline()
                if line:
                    decoded = line.decode('utf-8', errors='ignore').strip()
                    if decoded:
                        logs[node].append(decoded)
                        print(f"[{node}] {decoded}")
        except Exception as e:
            break

def run_test():
    global running
    
    print("[Test] Opening all COM ports...")
    for node, port in port_map.items():
        try:
            connections[node] = serial.Serial(port, 115200, timeout=0.1)
            print(f"[{node} on {port}] Opened successfully.")
        except Exception as e:
            print(f"[{node} on {port}] Failed to open: {e}")
            return

    threads = []
    for node in port_map:
        t = threading.Thread(target=read_serial, args=(node,))
        t.daemon = True
        t.start()
        threads.append(t)

    print("[Test] Waiting 10 seconds for active LoRa clock sync to settle...")
    time.sleep(10)

    print("\n[Test] Sending play trigger 't FF' (broadcast) to Master Node A...")
    try:
        connections["NODE_A"].write(b"t FF\n")
        connections["NODE_A"].flush()
    except Exception as e:
        print(f"[Test] Failed to write to Node A: {e}")

    print("[Test] Monitoring serial output for playback synchronization events...")
    time.sleep(12)
    running = False
    
    for node, ser in connections.items():
        try:
            ser.close()
        except:
            pass
            
    time.sleep(1)

    print("\n=================== VERIFICATION REPORT ===================")
    for node in port_map:
        played = False
        scheduled_time = None
        for line in logs[node]:
            if any(term in line for term in ["Scheduled playback", "Play trigger received", "READY to STREAMING", "Transition: STANDBY --> PLAY"]):
                played = True
            if any(term in line for term in ["playTime:", "at master time:", "Triggering playback"]):
                scheduled_time = line
        print(f"Node {node}: Played={played} | Timing Info: {scheduled_time}")

if __name__ == "__main__":
    run_test()
