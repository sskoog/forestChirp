#!/usr/bin/env python3
"""
MP3 Resampling Script for ESP32 Audio Nodes.
Finds all Variable Bit Rate (VBR) MP3 files under the 'data' directory,
moves them to a backup subfolder named 'VBR', and converts them to
Constant Bit Rate (CBR) at 32 kHz, Mono, 192 kbps.
"""

import os
import sys
import shutil
import subprocess

# Define FFMPEG search paths
FFMPEG_PATHS = [
    r"C:\ffmpeg\bin\ffmpeg.exe",
    r"C:\ffmpeg\bin\ffmpeg",
    "ffmpeg"
]

def check_and_install_mutagen():
    """Ensure mutagen is installed, otherwise attempt to install it."""
    try:
        import mutagen
    except ImportError:
        print("[*] Mutagen library not found. Attempting to install it via pip...")
        try:
            subprocess.check_call([sys.executable, "-m", "pip", "install", "mutagen"])
            print("[+] Mutagen successfully installed.")
        except subprocess.CalledProcessError as e:
            print(f"[-] Failed to install mutagen: {e}")
            print("Please run: pip install mutagen")
            sys.exit(1)

def get_ffmpeg_path():
    """Locate the ffmpeg executable on the system."""
    # 1. Check if ffmpeg is in the system PATH
    path = shutil.which("ffmpeg")
    if path:
        return path
    
    # 2. Check predefined paths
    for p in FFMPEG_PATHS:
        if os.path.isfile(p) or (os.name == 'nt' and os.path.isfile(p + '.exe')):
            return p
            
    return None

def process_mp3_files(data_dir, ffmpeg_path):
    """Scan and process all MP3 files in the given directory."""
    from mutagen.mp3 import MP3, BitrateMode
    
    print(f"[*] Scanning for MP3 files in: {os.path.abspath(data_dir)}")
    
    processed_count = 0
    skipped_count = 0
    failed_count = 0
    
    for root, dirs, files in os.walk(data_dir):
        # Prune 'VBR' directory to prevent processing files that were already moved/backed up
        if "VBR" in dirs:
            dirs.remove("VBR")
            
        for file in files:
            if not file.lower().endswith(".mp3"):
                continue
                
            filepath = os.path.join(root, file)
            
            try:
                audio = MP3(filepath)
            except Exception as e:
                print(f"[-] Could not parse metadata for {filepath}: {e}")
                failed_count += 1
                continue
                
            mode = getattr(audio.info, "bitrate_mode", None)
            
            # If the mode is VBR or ABR, we need to convert it
            if mode in (BitrateMode.VBR, BitrateMode.ABR):
                mode_str = "VBR" if mode == BitrateMode.VBR else "ABR"
                current_kbps = audio.info.bitrate // 1000
                print(f"\n[+] Found {mode_str} file: {filepath} ({current_kbps} kbps, {audio.info.sample_rate} Hz, {audio.info.channels}ch)")
                
                # Setup paths for moving the old file
                vbr_dir = os.path.join(root, "VBR")
                os.makedirs(vbr_dir, exist_ok=True)
                backup_path = os.path.join(vbr_dir, file)
                
                # Move original file to backup folder
                print(f"    Moving original to backup: {backup_path}")
                try:
                    # If backup already exists, we will overwrite it
                    if os.path.exists(backup_path):
                        os.remove(backup_path)
                    shutil.move(filepath, backup_path)
                except Exception as e:
                    print(f"    [-] Error backing up file: {e}")
                    failed_count += 1
                    continue
                    
                # Run ffmpeg to convert backup_path -> filepath (original location)
                # Output: CBR 192k, 32kHz, Mono
                cmd = [
                    ffmpeg_path,
                    "-y",                     # Overwrite output files without asking
                    "-i", backup_path,        # Input
                    "-codec:a", "libmp3lame",
                    "-b:a", "192k",           # CBR 192 kbps
                    "-ar", "32000",           # 32 kHz sample rate
                    "-ac", "1",               # Mono (1 channel)
                    filepath                  # Output to original path
                ]
                
                print(f"    Converting to CBR 192k, 32kHz, mono...")
                try:
                    # Run ffmpeg silently
                    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
                    if result.returncode == 0:
                        print(f"    [+] Resampled successfully: {filepath}")
                        processed_count += 1
                    else:
                        print(f"    [-] FFmpeg failed with exit code {result.returncode}")
                        print(f"    Error output:\n{result.stderr}")
                        # Rollback: restore original file from backup
                        if os.path.exists(backup_path):
                            if os.path.exists(filepath):
                                os.remove(filepath)
                            shutil.move(backup_path, filepath)
                            print(f"    [!] Restored original file to {filepath}")
                        failed_count += 1
                except Exception as e:
                    print(f"    [-] Unexpected error during conversion: {e}")
                    # Rollback
                    if os.path.exists(backup_path) and not os.path.exists(filepath):
                        shutil.move(backup_path, filepath)
                        print(f"    [!] Restored original file to {filepath}")
                    failed_count += 1
            else:
                # File is CBR or unknown mode, skip it
                skipped_count += 1
                
    print(f"\n{'-'*50}")
    print(f"Scan and Processing Complete:")
    print(f"  Converted (VBR -> CBR): {processed_count}")
    print(f"  Skipped (CBR/Unknown):  {skipped_count}")
    print(f"  Failed:                 {failed_count}")
    print(f"{'-'*50}")

def main():
    print("=== MP3 Resampler (VBR -> CBR 192k 32kHz Mono) ===")
    
    # 1. Check and install mutagen if needed
    check_and_install_mutagen()
    
    # 2. Check for FFmpeg
    ffmpeg_path = get_ffmpeg_path()
    if not ffmpeg_path:
        print("\n[-] Error: ffmpeg executable was not found on your system PATH or in common paths.")
        print("Please install ffmpeg or add it to your system PATH to run this script.")
        print("Installation tips:")
        print("  - Windows (cmd/PowerShell): winget install Gyan.FFmpeg")
        print("  - macOS (Homebrew):         brew install ffmpeg")
        print("  - Linux (Ubuntu/Debian):    sudo apt-get install ffmpeg")
        sys.exit(1)
        
    print(f"[+] Using ffmpeg at: {ffmpeg_path}")
    
    # 3. Locate the 'data' directory relative to script or workspace
    data_dir = "data"
    if not os.path.exists(data_dir):
        # Check parent folder or absolute path if script is run from a subfolder
        script_dir = os.path.dirname(os.path.abspath(__file__))
        data_dir = os.path.join(script_dir, "data")
        
    if not os.path.exists(data_dir):
        print(f"[-] Error: 'data' folder not found at '{os.path.abspath(data_dir)}'")
        print("Please run this script from the workspace root or ensure the 'data' folder exists.")
        sys.exit(1)
        
    # 4. Process files
    process_mp3_files(data_dir, ffmpeg_path)

if __name__ == "__main__":
    main()
