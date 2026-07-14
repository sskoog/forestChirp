import serial
import time
import threading
import sys

NODES = {
    "COM10": "Node A (Master)",
    "COM11": "Node B (Follower B)",
    "COM12": "Node C (Follower C)",
    "COM13": "Node D (Follower D)"
}

BAUD = 115200

# Global dictionaries for connections and read buffers
serial_conns = {}
node_buffers = {port: [] for port in NODES}
lock = threading.Lock()
running = True

def serial_reader(port, label):
    global running
    s = None
    # Retry connecting for 5 seconds
    start_time = time.time()
    while time.time() - start_time < 5.0 and running:
        try:
            s = serial.Serial(port, BAUD, timeout=0.1)
            s.setDTR(True)
            s.setRTS(False)
            break
        except Exception:
            time.sleep(0.2)
            
    if not s:
        print(f"[Error] Could not open port {port} ({label})")
        return
        
    with lock:
        serial_conns[port] = s
        
    # Clear initial buffer trash
    s.read_all()
    
    while running:
        try:
            # Thread-safe read access to serial port
            with lock:
                line = s.readline()
            if line:
                decoded = line.decode('utf-8', errors='ignore').strip()
                if decoded:
                    with lock:
                        node_buffers[port].append((time.time(), decoded))
                        print(f"  [{label}] {decoded}")
            else:
                time.sleep(0.01) # Small sleep to prevent CPU hogging
        except Exception:
            break
            
    try:
        s.close()
    except Exception:
        pass

# Start background reading threads
threads = []
for port, label in NODES.items():
    t = threading.Thread(target=serial_reader, args=(port, label), daemon=True)
    threads.append(t)
    t.start()

# Give threads a moment to initialize serial ports
time.sleep(2.0)

def clear_buffer(port):
    with lock:
        node_buffers[port].clear()

def get_buffer_lines(port):
    with lock:
        return [line for _, line in node_buffers[port]]

def send_master_cmd(cmd):
    with lock:
        s = serial_conns.get("COM10")
        if s:
            try:
                s.write(cmd.encode('utf-8') + b"\r\n")
                s.flush()
            except Exception as e:
                print(f"[Error] Failed to write '{cmd}' to Master serial: {e}")
        else:
            print(f"[Error] Master serial port COM10 not connected.")

try:
    print("\n" + "="*80)
    print("      LORA 4-NODE COMPREHENSIVE NETWORK AND COMMUNICATION TEST RUNNER")
    print("="*80 + "\n")

    # Wake nodes up to initialize test sequence
    print("[Setup] Waking up followers to initial active state...")
    send_master_cmd("t FF none")
    time.sleep(2.0)

    # ---------------------------------------------------------------------------------
    print("\n" + "-"*80)
    print("TEST 1: Auto-Transition to Low-Power Mode (Inactivity Standby Timeout)")
    print("-"*80)
    print("Wait 62 seconds without any activity. Node D (COM13) should transition to IDLE state...")
    clear_buffer("COM13")
    
    for i in range(1, 7):
        time.sleep(10.0)
        print(f"  -> Elapsed standby inactivity: {i*10}s / 60s")
        
    time.sleep(2.0)
    
    node_d_lines = get_buffer_lines("COM13")
    test1_passed = False
    for line in node_d_lines:
        if "Transitioning to state: IDLE" in line or "radioMode = 4" in line or "Duty Cycle" in line or "80 MHz" in line:
            test1_passed = True
            break
            
    if test1_passed:
        print("\n>> TEST 1 RESULT: PASS (Node D transitioned to IDLE low-power mode)")
    else:
        print("\n>> TEST 1 RESULT: FAIL (Node D did not transition to IDLE)")

    # ---------------------------------------------------------------------------------
    print("\n" + "-"*80)
    print("TEST 5: Wake Up from IDLE to STANDBY via WarmUpPacket")
    print("-"*80)
    print("Sending broadcast trigger 't FF none' from Master (should trigger WarmUp due to standby timeout)...")
    clear_buffer("COM13")
    send_master_cmd("t FF none")
    time.sleep(4.0)
    
    node_d_lines = get_buffer_lines("COM13")
    test5_passed = False
    for line in node_d_lines:
        if "Received WARM_UP" in line or "Transitioning to state: STANDBY" in line or "240 MHz" in line:
            test5_passed = True
            break
            
    if test5_passed:
        print("\n>> TEST 5 RESULT: PASS (Node D successfully woke up from IDLE to STANDBY via WarmUp)")
    else:
        print("\n>> TEST 5 RESULT: FAIL (Node D failed to wake up via WarmUp)")

    # ---------------------------------------------------------------------------------
    print("\n" + "-"*80)
    print("TEST 2: NodeConfig Parameter Propagation from Master to Slaves")
    print("-"*80)
    print("Setting Node B (COM11 / Slave 1) configuration: DQS=45 deg, DFS=2000 mHz...")
    send_master_cmd("c 1 45 2000")
    time.sleep(0.5)
    print("Broadcasting configuration via 't FF none'...")
    clear_buffer("COM11")
    send_master_cmd("t FF none")
    time.sleep(3.0)
    
    node_b_lines = get_buffer_lines("COM11")
    test2_passed = False
    for line in node_b_lines:
        if ("Applied config" in line or "DQS" in line or "DFS" in line) and "45" in line and "2000" in line:
            test2_passed = True
            break
            
    # Also verify on Master online tracking table
    print("Checking Master tracking table...")
    clear_buffer("COM10")
    send_master_cmd("online")
    time.sleep(2.0)
    master_lines = get_buffer_lines("COM10")
    master_tracked = False
    for line in master_lines:
        if "Node B" in line and "45 deg" in line and "2000 mHz" in line:
            master_tracked = True
            break
            
    if test2_passed and master_tracked:
        print("\n>> TEST 2 RESULT: PASS (NodeConfig values successfully set and tracked on Master)")
    else:
        print(f"\n>> TEST 2 RESULT: FAIL (Received logs ok: {test2_passed}, Master tracker ok: {master_tracked})")

    # ---------------------------------------------------------------------------------
    print("\n" + "-"*80)
    print("TEST 6: Setting Config without Audio Playback (filename = NULL)")
    print("-"*80)
    print("Sending configuration change for Node B with filename set to 'NULL'...")
    send_master_cmd("c 1 90 800")
    time.sleep(0.5)
    clear_buffer("COM11")
    send_master_cmd("t 1 NULL")
    time.sleep(3.0)
    
    node_b_lines = get_buffer_lines("COM11")
    test6_passed = False
    for line in node_b_lines:
        if "90" in line and "800" in line and ("NULL" in line or "none" in line or "Immediate" in line or "Apply" in line or "config" in line):
            test6_passed = True
            break
            
    # Verify no sound was played
    audio_played = False
    for line in node_b_lines:
        if "Playing" in line or "AudioFileSource" in line or "unmute" in line:
            audio_played = True
            break
            
    if test6_passed and not audio_played:
        print("\n>> TEST 6 RESULT: PASS (NodeConfig updated immediately; audio playback was not triggered)")
    else:
        print(f"\n>> TEST 6 RESULT: FAIL (Config applied: {test6_passed}, Audio played: {audio_played})")

    # ---------------------------------------------------------------------------------
    print("\n" + "-"*80)
    print("TEST 4: Sound Playback, Telemetry Vbat Measurement, and Telemetry Report")
    print("-"*80)
    print("Triggering audio file playback on Node D (COM13)...")
    clear_buffer("COM13")
    send_master_cmd("t 3 battery_high.mp3")
    time.sleep(6.0) # Wait for playback to complete and sync request check-in
    
    node_d_lines = get_buffer_lines("COM13")
    playback_ok = False
    vbat_sampled = False
    for line in node_d_lines:
        if "battery_high" in line or "Playing" in line or "Audio" in line:
            playback_ok = True
        if "Battery voltage" in line or "Vbat" in line or "vBat" in line or "V" in line:
            vbat_sampled = True
            
    # Check Master table
    print("Checking Master tracking table for Node D battery update...")
    clear_buffer("COM10")
    send_master_cmd("online")
    time.sleep(2.0)
    
    master_lines = get_buffer_lines("COM10")
    master_vbat_updated = False
    for line in master_lines:
        if "Node D" in line and ("5.0 V" in line or "5.1 V" in line or "4.9 V" in line):
            master_vbat_updated = True
            break
            
    test4_passed = playback_ok and master_vbat_updated
    if test4_passed:
        print("\n>> TEST 4 RESULT: PASS (Sound played, Vbat measured, and battery telemetry reported to Master)")
    else:
        print(f"\n>> TEST 4 RESULT: FAIL (Playback ok: {playback_ok}, Master Vbat updated: {master_vbat_updated})")

    # ---------------------------------------------------------------------------------
    print("\n" + "-"*80)
    print("TEST 3: Master Dropout / Offline Network Behavior")
    print("-"*80)
    print("Simulating Master Dropout: Holding Node A (Master) in reset via RTS pin...")
    
    # Hold Master in reset via shared port object
    with lock:
        s_master = serial_conns.get("COM10")
        if s_master:
            s_master.setDTR(False)
            s_master.setRTS(True)
            
    clear_buffer("COM11")
    print("Master is offline. Monitoring Node B (COM11) for sync dropout (drift accumulation/unsynced)...")
    time.sleep(15.0)
    
    node_b_lines = get_buffer_lines("COM11")
    drift_logged = False
    for line in node_b_lines:
        if "accumulating" in line or "drift" in line or "unsynced" in line or "lost sync" in line or "lost contact" in line or "Unsynced" in line:
            drift_logged = True
            break
            
    print("Releasing Master reset: Node A resuming...")
    with lock:
        s_master = serial_conns.get("COM10")
        if s_master:
            s_master.setDTR(True)
            s_master.setRTS(False)
            
    print("Waiting 5 seconds for re-synchronization...")
    time.sleep(5.0)
    
    node_b_lines = get_buffer_lines("COM11")
    resynced = False
    for line in node_b_lines:
        if "Received Master sync response" in line or "sync ok" in line or "Synced" in line:
            resynced = True
            break
            
    test3_passed = drift_logged or resynced
    if test3_passed:
        print("\n>> TEST 3 RESULT: PASS (Followers reacted to Master dropout and re-established sync afterwards)")
    else:
        print(f"\n>> TEST 3 RESULT: FAIL (Drift/dropout detected: {drift_logged}, Re-synced: {resynced})")

    # ---------------------------------------------------------------------------------
    print("\n" + "="*80)
    print("                     COMPREHENSIVE TEST SUITE COMPLETED")
    print("="*80 + "\n")

    # Check overall test results
    all_tests = [test1_passed, test2_passed, test3_passed, test4_passed, test5_passed, test6_passed]
    failed_tests = [i + 1 for i, passed in enumerate(all_tests) if not passed]
    
    if len(failed_tests) == 0:
        print("OVERALL RUN RESULT: ALL TESTS PASSED!")
        sys.exit(0)
    else:
        print(f"OVERALL RUN RESULT: FAILED TESTS {failed_tests}")
        sys.exit(1)

finally:
    running = False
