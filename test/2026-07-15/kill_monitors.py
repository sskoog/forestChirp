import psutil

def kill_monitors():
    for p in psutil.process_iter(attrs=['pid', 'name']):
        try:
            if 'python' in p.info['name'].lower():
                cmd = p.cmdline()
                if any('monitor' in arg.lower() for arg in cmd):
                    print(f"Killing process {p.info['pid']} ({p.info['name']}): {cmd}")
                    p.kill()
            elif 'pio' in p.info['name'].lower():
                print(f"Killing process {p.info['pid']} ({p.info['name']})")
                p.kill()
        except Exception as e:
            pass

if __name__ == '__main__':
    kill_monitors()
