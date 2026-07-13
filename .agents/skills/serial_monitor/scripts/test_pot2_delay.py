import serial
import time
import threading

master_port = 'COM10'
slave_port = 'COM13'

master_lines = []
slave_lines = []

running = True
master_ser = None

def read_master():
    global running, master_ser
    print(f"[Python] Opening {master_port} (MASTER)...")
    try:
        master_ser = serial.Serial(master_port, 115200, timeout=1)
        master_ser.reset_input_buffer()
    except Exception as e:
        print(f"[Python] Error opening Master: {e}")
        return

    while running:
        try:
            if master_ser.in_waiting:
                line = master_ser.readline().decode('utf-8', errors='ignore').strip()
                if line:
                    print(f"[MASTER] {line}")
                    master_lines.append((time.time(), line))
        except Exception as e:
            print(f"[Python] Master read error: {e}")
            break
        time.sleep(0.01)
    
    if master_ser:
        master_ser.close()

def read_slave():
    global running
    print(f"[Python] Opening {slave_port} (SLAVE)...")
    
    try:
        s = serial.Serial(slave_port, 115200)
        s.dtr = False
        s.rts = True
        time.sleep(0.1)
        s.rts = False
        time.sleep(0.1)
        s.close()
        print("[Python] Slave reset triggered. Waiting for port to re-appear...")
    except Exception as e:
        print(f"[Python] Slave initial reset failed: {e}")

    time.sleep(1.0)
    slave_ser = None
    while running:
        if slave_ser is None:
            try:
                slave_ser = serial.Serial(slave_port, 115200, timeout=1)
                print(f"[Python] Reconnected to Slave on {slave_port}")
            except Exception:
                time.sleep(0.5)
                continue

        try:
            if slave_ser.in_waiting:
                line = slave_ser.readline().decode('utf-8', errors='ignore').strip()
                if line:
                    print(f"[SLAVE] {line}")
                    slave_lines.append((time.time(), line))
        except Exception as e:
            print(f"[Python] Slave read error: {e}")
            slave_ser.close()
            slave_ser = None
        time.sleep(0.01)
    
    if slave_ser:
        slave_ser.close()

def trigger_play():
    time.sleep(15.0)
    print("\n[Python] ---> Sending trigger command 'p' to Master <---")
    global master_ser
    if master_ser and master_ser.is_open:
        try:
            master_ser.write(b"p\n")
            master_ser.flush()
        except Exception as e:
            print(f"[Python] Error writing to Master serial: {e}")
    else:
        print("[Python] Error: Master serial is not open or available!")

t_master = threading.Thread(target=read_master)
t_slave = threading.Thread(target=read_slave)

t_master.start()
t_slave.start()

# Start the trigger timer
threading.Thread(target=trigger_play).start()

try:
    time.sleep(26.0)
finally:
    running = False
    t_master.join()
    t_slave.join()

print("\n--- Analyze Playback Triggers ---")
m_trigger = None
s_trigger = None

for ts, line in master_lines:
    if "Master broadcasted play trigger" in line:
        m_trigger = (ts, line)
        print(f"Master Broadcast: {line}")

for ts, line in slave_lines:
    if "Play trigger received" in line or "Scheduled playback of" in line:
        s_trigger = (ts, line)
        print(f"Slave Scheduled: {line}")

if m_trigger and s_trigger:
    print("[Python] Success: Both trigger events captured!")
else:
    print("[Python] Warning: Could not find both trigger events in logs.")
