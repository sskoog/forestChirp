import serial
import time

master_port = "COM10"
BAUD = 115200

try:
    print("[Test] Connecting to Master on COM10...")
    m = serial.Serial(master_port, BAUD, timeout=1.0)
    m.setDTR(True)
    m.setRTS(False)
    time.sleep(2.0)
    
    # Clear read buffer
    m.read_all()
    
    # Send broadcast trigger to wake up followers
    print("[Test] Sending wakeup broadcast 't FF none' to followers...")
    m.write(b"t FF none\r\n")
    time.sleep(1.0)
    
    # Wait for check-ins
    print("[Test] Waiting 4 seconds for follower check-ins with battery telemetry...")
    time.sleep(4.0)
    
    # Send 'online' command to check live telemetry
    print("[Test] Querying live tracking table...")
    m.read_all()
    m.write(b"online\r\n")
    
    # Print live results
    start_time = time.time()
    while time.time() - start_time < 3.0:
        line = m.readline()
        if line:
            print(f"[Master] {line.decode('utf-8', errors='ignore').strip()}")
            
    # Test manual command simulation: set Slave 2 (Node C) to online with 12.6V (126)
    print("\n[Test] Simulating Node C (Slave 2) status override: Online=1, vBat=12.6V (126)...")
    m.write(b"s 2 1 126\r\n")
    time.sleep(0.5)
    
    # Test manual command simulation: set Slave 3 (Node D) to online with 11.1V (111)
    print("[Test] Simulating Node D (Slave 3) status override: Online=1, vBat=11.1V (111)...")
    m.write(b"s 3 1 111\r\n")
    time.sleep(0.5)
    
    # Query final status table
    print("[Test] Querying final status table with simulated values...")
    m.read_all()
    m.write(b"online\r\n")
    
    start_time = time.time()
    while time.time() - start_time < 3.0:
        line = m.readline()
        if line:
            print(f"[Master] {line.decode('utf-8', errors='ignore').strip()}")
            
    m.close()
except Exception as e:
    print(f"Error: {e}")
