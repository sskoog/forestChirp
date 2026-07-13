import serial
import threading
import time

def read_port(port_name, write_queue):
    try:
        ser = serial.Serial(port_name, 115200, timeout=1)
        # Enable DTR and RTS for native USB CDC communication
        ser.dtr = True
        ser.rts = True
        print(f"Opened {port_name} successfully.")
        
        # Flush buffers
        ser.reset_input_buffer()
        ser.reset_output_buffer()

        # Thread to handle writing to the port
        def writer():
            while True:
                data = write_queue.get()
                if data is None:
                    break
                ser.write(data)
                ser.flush()

        if write_queue:
            import queue
            write_thread = threading.Thread(target=writer, daemon=True)
            write_thread.start()

        while True:
            line = ser.readline()
            if line:
                try:
                    decoded = line.decode('utf-8', errors='ignore').strip()
                    if decoded:
                        print(f"[{port_name}] {decoded}")
                except Exception as e:
                    pass
    except Exception as e:
        print(f"Error on {port_name}: {e}")

if __name__ == '__main__':
    import queue
    master_write_queue = queue.Queue()

    t1 = threading.Thread(target=read_port, args=("COM10", master_write_queue), daemon=True)
    t2 = threading.Thread(target=read_port, args=("COM13", None), daemon=True)
    t1.start()
    t2.start()
    
    # Wait 10 seconds to collect boot messages, then trigger simulated click
    time.sleep(10)
    print("\n>>> Triggering Simulated Master Click ('p') on COM10... <<<\n")
    master_write_queue.put(b"p\n")

    # Monitor for 30 seconds to capture state machine transitions
    time.sleep(30)
    print("Monitoring finished.")
