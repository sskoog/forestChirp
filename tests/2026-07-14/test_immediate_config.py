import serial
import time
import threading

master_port = "COM10"
follower_port = "COM13"
BAUD = 115200

success = False
follower_logs = []

def read_follower():
    global success
    try:
        s = serial.Serial(follower_port, BAUD, timeout=1.0)
        s.setDTR(True)
        s.setRTS(False)
        start_time = time.time()
        while time.time() - start_time < 12.0:
            line = s.readline()
            if line:
                decoded = line.decode('utf-8', errors='ignore').strip()
                if decoded:
                    follower_logs.append(decoded)
                    print(f"[Node D] {decoded}")
                    if "Applied immediate config for targeted Node 3" in decoded:
                        success = True
        s.close()
    except Exception as e:
        print(f"Error reading follower: {e}")

# Start follower monitoring thread
t = threading.Thread(target=read_follower)
t.start()

# Wait 2 seconds, then open master and send command
time.sleep(2.0)
try:
    print("[Test] Opening Master and sending command...")
    m = serial.Serial(master_port, BAUD, timeout=1.0)
    m.setDTR(True)
    m.setRTS(False)
    
    # Wait a moment for connection
    time.sleep(1.0)
    
    # Send configuration update c 3 90 400 (DQS=90, DFS=400)
    print("[Test] Setting Node 3 config on Master: DQS=90, DFS=400")
    m.write(b"c 3 90 400\r\n")
    time.sleep(0.5)
    
    # Trigger immediate sync propagation
    print("[Test] Sending PLAY_TRIGGER with filename 'none'")
    m.write(b"t 3 none\r\n")
    time.sleep(1.0)
    
    m.close()
except Exception as e:
    print(f"Error writing to Master: {e}")

t.join()

if success:
    print("\nSUCCESS: Follower Node D received and applied immediate configuration without restarting playback!")
    exit(0)
else:
    print("\nFAILURE: Follower Node D did not log the expected immediate config change.")
    exit(1)
