import os
import subprocess
import sys
import shutil

# Custom FFMPEG path configuration.
# If ffmpeg is not in your system PATH, set this to the absolute path of ffmpeg.exe.
# The script will try to use the path you configured in your other test script, or fallback to "ffmpeg".
FFMPEG_PATH = r"C:/ffmpeg/bin/ffmpeg.exe"

def check_ffmpeg():
    """Check if ffmpeg is available at FFMPEG_PATH or in system PATH."""
    if os.path.isabs(FFMPEG_PATH):
        return os.path.isfile(FFMPEG_PATH) or os.path.isfile(FFMPEG_PATH + ".exe")
    return shutil.which(FFMPEG_PATH) is not None

def convert_wavs(target_dir):
    if not os.path.exists(target_dir):
        print(f"Error: Target directory '{target_dir}' not found.")
        sys.exit(1)

    global FFMPEG_PATH
    if not check_ffmpeg():
        # Fallback to system path ffmpeg if custom path doesn't exist
        if shutil.which("ffmpeg"):
            FFMPEG_PATH = "ffmpeg"
        else:
            print("Error: 'ffmpeg' was not found at C:/ffmpeg/bin/ffmpeg.exe or in your system PATH.")
            print("Please ensure FFmpeg is installed and configure the FFMPEG_PATH variable in this script.")
            sys.exit(1)

    # Find all wav files in the target directory
    files = [f for f in os.listdir(target_dir) if f.lower().endswith(".wav")]
    
    if not files:
        print(f"No WAV files found in directory: {target_dir}")
        return

    print(f"Found {len(files)} WAV files to convert in: {target_dir}")
    print(f"Using FFmpeg: {FFMPEG_PATH}")
    print("Conversion Settings: 32 kHz | VBR Quality V5 (approx. 90-130 kbps depending on source)\n")

    success_count = 0
    for file in files:
        wav_path = os.path.join(target_dir, file)
        
        # Replace the extension with .mp3
        base_name = os.path.splitext(file)[0]
        mp3_name = f"{base_name}.mp3"
        mp3_path = os.path.join(target_dir, mp3_name)
        
        # Build command: ffmpeg -y -i <in> -ar 32000 -codec:a libmp3lame -q:a 5 <out>
        cmd = [
            FFMPEG_PATH, 
            "-y", 
            "-i", wav_path, 
            "-ar", "32000", 
            "-codec:a", "libmp3lame", 
            "-q:a", "5", 
            mp3_path
        ]
        
        print(f"Converting: {file} -> {mp3_name}...", end="", flush=True)
        try:
            result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
            if os.path.exists(mp3_path):
                file_size_mb = os.path.getsize(mp3_path) / (1024 * 1024)
                print(f" Success ({file_size_mb:.3f} MB)")
                success_count += 1
            else:
                print(" Failed (Output file not created)")
        except subprocess.CalledProcessError as e:
            print(f" Error during conversion:\n{e.stderr.decode('utf-8', errors='ignore')}")
            
    print(f"\nSuccessfully converted {success_count} of {len(files)} files.")

if __name__ == "__main__":
    # Target directory is the folder where this script is located
    current_dir = os.path.dirname(os.path.abspath(__file__))
    convert_wavs(current_dir)
