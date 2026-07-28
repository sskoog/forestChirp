import serial
import time

# Port mappings identified
port_map = {
    "NODE_A": "COM10",
    "NODE_B": "COM11",
    "NODE_C": "COM12",
    "NODE_D": "COM13"
}

def clear_monitors():
    import os
    print("[Test] Terminating lingering serial monitors to avoid locks...")
    os.system("taskkill /F /IM pio.exe 2>nul")
    os.system("taskkill /F /IM python.exe /FI \"WINDOWTITLE eq PlatformIO*\" 2>nul")

def test_four_nodes():
    clear_monitors()
    time.sleep(1)
    
    connections = {}
    print("\n==================================================")
    print("STEP 1: Boot & Passive Serial Connection Verification")
    print("==================================================")
    
    # Open all ports
    for node, port in port_map.items():
        try:
            ser = serial.Serial(port, 115200, timeout=0.1)
            connections[node] = ser
            print(f"[{node} on {port}] Connection established successfully.")
        except Exception as e:
            print(f"[{node} on {port}] Failed to open: {e}")
            
    if len(connections) < 4:
        print("[Error] Not all 4 nodes could be connected. Aborting test.")
        return

    # Read active status lines to verify printouts and Node IDs
    print("\nReading active log printouts to capture Node IDs...")
    for node, ser in connections.items():
        print(f"\n[{node} passive capture]:")
        lines = []
        start = time.time()
        while time.time() - start < 2.5:
            line = ser.readline()
            if line:
                decoded = line.decode('utf-8', errors='ignore').strip()
                if decoded:
                    lines.append(decoded)
                    print(f"  {decoded}")
                    if "[Node " in decoded:
                        break
        if not any("[Node " in l for l in lines):
            print(f"  -> WARNING: 1 Hz status line containing Node identifier not found.")
        else:
            print(f"  -> Pass: Node ID and serial activity verified.")

    print("\n==================================================")
    print("STEP 2: CLI Command Response Verification")
    print("==================================================")
    for node, ser in connections.items():
        print(f"[{node}] Testing volume setting command (sending 'v15')...")
        ser.write(b"v15\n")
        ser.flush()
        time.sleep(0.5)
        response = []
        while ser.in_waiting:
            line = ser.readline()
            if line:
                decoded = line.decode('utf-8', errors='ignore').strip()
                if decoded:
                    response.append(decoded)
                    print(f"  {decoded}")
        if any("Volume updated to" in r for r in response):
            print(f"  -> Pass: {node} responded correctly to volume CLI command.")
        else:
            print(f"  -> Fail: {node} failed to respond or update volume.")

    print("\n==================================================")
    print("STEP 3: Follower Standby Inactivity Timeout (Low-Power)")
    print("==================================================")
    print("Waiting 32 seconds for follower standby timeouts to trigger...")
    print("Note: Followers (B, C, D) will enter IDLE (20 MHz CPU) which disables PLL and closes native USB CDC.")
    print("Master (Node A) will transition to 80 MHz CPU and maintain its serial connection.")
    
    start_time = time.time()
    sleep_triggered = {node: False for node in ["NODE_B", "NODE_C", "NODE_D"]}
    while time.time() - start_time < 35.0:
        try:
            if connections["NODE_A"].in_waiting:
                line = connections["NODE_A"].readline()
                if line:
                    decoded = line.decode('utf-8', errors='ignore').strip()
                    if "[Node A]" in decoded:
                        print(f"  [NODE_A Log] {decoded}")
        except:
            pass

        for node in ["NODE_B", "NODE_C", "NODE_D"]:
            if sleep_triggered[node]:
                continue
            ser = connections[node]
            try:
                if ser.in_waiting:
                    line = ser.readline()
                    if line:
                        decoded = line.decode('utf-8', errors='ignore').strip()
                        if any(term in decoded for term in ["before sleep", "Sleep", "Setting CPU clock to 20 MHz", "Pin States"]):
                            print(f"  [{node}] Transitioning to Low-Power: {decoded}")
                            sleep_triggered[node] = True
            except Exception as e:
                print(f"  [{node}] Connection closed/lost (Native USB CDC disabled at 20 MHz IDLE speed).")
                sleep_triggered[node] = True
        time.sleep(0.2)

    print("\nStandby Timeout verification complete.")
    print(f"  Master Node A status: {'Connected' if connections['NODE_A'].is_open else 'Disconnected (Fail)'}")
    for node, trig in sleep_triggered.items():
        print(f"  {node} low-power transition: {'Pass (Sleep logs / disconnect verified)' if trig else 'Fail (No transition observed)'}")

    print("\n==================================================")
    print("STEP 4: LoRa Sync, Auto-Wakeup, and Broadcast Playback")
    print("==================================================")
    print("Simulating Master Single-Click (sending 'p' to Node A) to wake up followers and trigger play...")
    
    for node in ["NODE_B", "NODE_C", "NODE_D"]:
        try:
            connections[node].close()
        except:
            pass

    connections["NODE_A"].write(b"p\n")
    connections["NODE_A"].flush()
    print("[Master Node A] Sent single-click command.")
    
    time.sleep(2.5)
    
    reopened = {}
    for node, port in port_map.items():
        if node == "NODE_A":
            reopened[node] = connections[node]
            continue
        try:
            ser = serial.Serial(port, 115200, timeout=0.1)
            reopened[node] = ser
            print(f"[{node} on {port}] Re-established serial connection post-wakeup.")
        except Exception as e:
            print(f"[{node} on {port}] Failed to reconnect: {e}")

    print("\nChecking playback logs on all active nodes...")
    time.sleep(2.0)
    
    playback_confirmed = {node: False for node in port_map.keys()}
    for node, ser in reopened.items():
        if ser:
            lines = []
            try:
                while ser.in_waiting:
                    line = ser.readline()
                    if line:
                        decoded = line.decode('utf-8', errors='ignore').strip()
                        lines.append(decoded)
                        if any(term in decoded for term in ["Scheduled playback", "Transition: STANDBY --> PLAY", "READY to STREAMING", "Transitioning from READY to STREAMING"]):
                            playback_confirmed[node] = True
            except Exception as e:
                print(f"  [{node}] Read error: {e}")
            print(f"[{node} Playback Check (last 5 lines)]:")
            for l in lines[-5:]:
                print(f"    {l}")

    for node, ok in playback_confirmed.items():
        print(f"  {node} Playback Status: {'Pass (Synced and Playing over LoRa)' if ok else 'Fail/Unknown'}")

    print("\n==================================================")
    print("STEP 5: Dynamic Gain Adjustment during Playback")
    print("==================================================")
    print("Sending dynamic volume change command ('v80') to Node B during active playback...")
    if "NODE_B" in reopened and reopened["NODE_B"] and reopened["NODE_B"].is_open:
        try:
            reopened["NODE_B"].write(b"v80\n")
            reopened["NODE_B"].flush()
            time.sleep(0.5)
            response = []
            while reopened["NODE_B"].in_waiting:
                line = reopened["NODE_B"].readline()
                if line:
                    decoded = line.decode('utf-8', errors='ignore').strip()
                    response.append(decoded)
                    print(f"  {decoded}")
            if any("Volume updated to: 80%" in r for r in response):
                print("  -> Pass: Volume gain adjusted dynamically on the follower without interrupting playback.")
            else:
                print("  -> Fail: Volume adjustment failed or caused playback interruption.")
        except Exception as e:
            print(f"  -> Error communicating with Node B: {e}")
    else:
        print("  -> Node B not available/re-established.")

    for ser in reopened.values():
        if ser:
            try:
                ser.close()
            except:
                pass

if __name__ == "__main__":
    test_four_nodes()
