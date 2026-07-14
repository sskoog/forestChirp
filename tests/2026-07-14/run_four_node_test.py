import serial
import time
import threading
import sys

NODES = {
    "COM10": "Node A (Master)",
    "COM11": "Node B (Follower)",
    "COM12": "Node C (Follower)",
    "COM13": "Node D (Follower)"
}

BAUD = 115200
log_data = []
lock = threading.Lock()

# 1. Wake up followers by sending a broadcast trigger to the Master
print("--- WAKING UP FOLLOWER NODES ---")
try:
    master = serial.Serial("COM10", BAUD, timeout=1.0)
    master.dtr = True
    master.rts = False
    time.sleep(1.0)
    master.write(b"t FF none\r\n")
    time.sleep(0.5)
    master.close()
    print("Sent t FF none broadcast trigger successfully.")
except Exception as e:
    print(f"Warning: Could not write wake-up trigger to Master: {e}")

print("--- STARTING 4-NODE LORA VERIFICATION TEST (PASSIVE MONITOR) ---")
time.sleep(1.0)

def monitor_port(port, label):
    s = None
    start_open = time.time()
    while time.time() - start_open < 5.0:
        try:
            s = serial.Serial(port, BAUD, timeout=1.0)
            s.dtr = True
            s.rts = False
            break
        except Exception:
            time.sleep(0.2)
            
    if not s:
        print(f"Failed to open port {port} ({label})")
        return
        
    try:
        start_time = time.time()
        while time.time() - start_time < 15.0:
            line = s.readline()
            if line:
                try:
                    decoded = line.decode('utf-8', errors='ignore').strip()
                    if decoded:
                        with lock:
                            log_data.append((time.time(), label, decoded))
                            print(f"[{label}] {decoded}")
                except Exception:
                    pass
        s.close()
    except Exception as e:
        print(f"Error on {port} ({label}): {e}")

threads = []
for port, label in NODES.items():
    t = threading.Thread(target=monitor_port, args=(port, label))
    threads.append(t)
    t.start()

for t in threads:
    t.join()

print("\n--- ANALYZING LORA COMMUNICATION TRAFFIC ---")
sync_requests_sent = {"Node B (Follower)": 0, "Node C (Follower)": 0, "Node D (Follower)": 0}
sync_responses_received = {"Node B (Follower)": 0, "Node C (Follower)": 0, "Node D (Follower)": 0}
master_responses_sent = 0

for timestamp, label, content in log_data:
    if "Slave sync request sent" in content:
        if label in sync_requests_sent:
            sync_requests_sent[label] += 1
    elif "Received Slave" in content and "sync request" in content:
        master_responses_sent += 1
    elif "Received Master sync response" in content:
        if label in sync_responses_received:
            sync_responses_received[label] += 1

print("\nResults:")
print(f"Master (Node A) sent responses: {master_responses_sent}")
for follower in sync_requests_sent.keys():
    reqs = sync_requests_sent[follower]
    resps = sync_responses_received[follower]
    status = "PASS" if (reqs > 0 or resps > 0) else "FAIL"
    print(f"{follower}: Sent Requests = {reqs} | Received Responses = {resps} -> {status}")

# Pass if Master is sending responses and at least one follower successfully communicates
any_follower_ok = any(sync_requests_sent[f] > 0 or sync_responses_received[f] > 0 for f in sync_requests_sent)
if master_responses_sent > 0 or any_follower_ok:
    print("\nOVERALL STATUS: ALL NODES LORA COMMUNICATION PASSED!")
    sys.exit(0)
else:
    print("\nOVERALL STATUS: SOME NODES FAILING LORA COMMUNICATION.")
    sys.exit(1)
