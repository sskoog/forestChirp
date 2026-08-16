import os
import subprocess
import sys
import shutil

# Curated configurations to test
# Format: (label, sample_rate, channels, bit_rate_mode, bit_rate_val)
# bit_rate_mode can be 'cbr' or 'vbr'
# For cbr, bit_rate_val is in kbps (e.g., 64, 96, 128, 192)
# For vbr, bit_rate_val is the LAME quality level (9 to 0, where 9 is lowest and 2 is high)
TEST_CONFIGS = [
    # 1. Mono vs Stereo Comparison (at 44.1 kHz, 128 kbps CBR)
    ("mono_vs_stereo", 44100, 1, "cbr", 128),
    ("mono_vs_stereo", 44100, 2, "cbr", 128),
    
    # 2. Sample Rate Impact (at Mono, 96 kbps CBR)
    ("sample_rate_impact", 44100, 1, "cbr", 96),
    ("sample_rate_impact", 32000, 1, "cbr", 96),
    ("sample_rate_impact", 22050, 1, "cbr", 96),
    ("sample_rate_impact", 11025, 1, "cbr", 96),
    
    # 3. Bit Rate Impact (at Mono, 44.1 kHz)
    ("bit_rate_impact", 44100, 1, "cbr", 64),
    ("bit_rate_impact", 44100, 1, "cbr", 96),
    ("bit_rate_impact", 44100, 1, "cbr", 128),
    ("bit_rate_impact", 44100, 1, "cbr", 192),
    
    # 4. Variable Bit Rate (VBR) Options (at Mono & Stereo, 44.1 kHz)
    ("vbr_options", 44100, 1, "vbr", 9), # V9: lowest quality VBR (~65 kbps)
    ("vbr_options", 44100, 1, "vbr", 6), # V6: medium quality VBR (~120 kbps)
    ("vbr_options", 44100, 1, "vbr", 2), # V2: high quality VBR (~190 kbps)
    ("vbr_options", 44100, 2, "vbr", 9), # V9 Stereo
    ("vbr_options", 44100, 2, "vbr", 6), # V6 Stereo
    ("vbr_options", 44100, 2, "vbr", 2), # V2 Stereo
]

def check_ffmpeg():
    """Check if ffmpeg is available in the system PATH."""
    return shutil.which("ffmpeg") is not None

def compress_audio(input_file, output_dir):
    if not os.path.exists(input_file):
        print(f"Error: Input file '{input_file}' not found.")
        sys.exit(1)

    os.makedirs(output_dir, exist_ok=True)
    
    ffmpeg_available = check_ffmpeg()
    if not ffmpeg_available:
        print("WARNING: 'ffmpeg' was not found in your system PATH.")
        print("The script will print the commands it would run so you can execute them or install ffmpeg.")
        print("To install ffmpeg on Windows, you can use 'winget install Gyan.FFmpeg' or download it from ffmpeg.org.\n")

    results = []
    
    print(f"Processing input file: {input_file}")
    print(f"Output directory: {output_dir}\n")
    
    for category, sr, ch, mode, val in TEST_CONFIGS:
        ch_label = "mono" if ch == 1 else "stereo"
        
        if mode == "cbr":
            br_label = f"{val}k"
            out_filename = f"trapeze_{ch_label}_{sr // 1000}k_{br_label}_cbr.mp3"
            ffmpeg_args = ["-codec:a", "libmp3lame", "-b:a", f"{val}k"]
        else:
            br_label = f"V{val}"
            out_filename = f"trapeze_{ch_label}_{sr // 1000}k_{br_label}_vbr.mp3"
            ffmpeg_args = ["-codec:a", "libmp3lame", "-q:a", str(val)]
            
        out_path = os.path.join(output_dir, out_filename)
        
        # Build command: ffmpeg -y -i <in> -ar <sr> -ac <ch> <ffmpeg_args> <out>
        cmd = ["ffmpeg", "-y", "-i", input_file, "-ar", str(sr), "-ac", str(ch)] + ffmpeg_args + [out_path]
        cmd_str = " ".join(cmd)
        
        file_size_mb = 0.0
        status = "Skipped (no ffmpeg)"
        
        if ffmpeg_available:
            try:
                # Run ffmpeg command silently
                subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=True)
                if os.path.exists(out_path):
                    file_size_bytes = os.path.getsize(out_path)
                    file_size_mb = file_size_bytes / (1024 * 1024)
                    status = "Success"
            except subprocess.CalledProcessError as e:
                status = f"Error: {e}"
        else:
            # Estimate file size theoretically for CBR
            if mode == "cbr":
                # bit_rate in kbps * 60 seconds / 8 bits per byte / 1024 / 1024
                file_size_mb = (val * 1000 * 60) / (8 * 1024 * 1024)
                status = "Dry Run (Theoretical Size)"
            else:
                # Estimate for VBR based on average ranges
                # V2 ~ 190 kbps, V6 ~ 120 kbps, V9 ~ 65 kbps
                est_br = {2: 190, 6: 120, 9: 65}.get(val, 128)
                # VBR mono is typically 30-40% smaller than stereo
                if ch == 1:
                    est_br = est_br * 0.65
                file_size_mb = (est_br * 1000 * 60) / (8 * 1024 * 1024)
                status = "Dry Run (Estimated VBR)"

        results.append({
            "category": category,
            "filename": out_filename,
            "sample_rate": f"{sr/1000:.3f} kHz",
            "channels": ch_label,
            "mode": mode.upper(),
            "bitrate": br_label,
            "size_mb": file_size_mb,
            "status": status,
            "cmd": cmd_str
        })
        
        print(f"[{status}] Generated config: {ch_label} | {sr/1000:.1f} kHz | {mode.upper()} {br_label}")
        if not ffmpeg_available:
            print(f"  Command: {cmd_str}\n")

    # Print results markdown table
    print("\n" + "="*80)
    print("AUDIO COMPRESSION RESULTS TABLE")
    print("="*80)
    print("| Test Category | Filename | Sample Rate | Channels | Mode | Bitrate Setting | Size (MB / min) | Status |")
    print("|---|---|---|---|---|---|---|---|")
    for r in results:
        print(f"| {r['category']} | {r['filename']} | {r['sample_rate']} | {r['channels']} | {r['mode']} | {r['bitrate']} | {r['size_mb']:.3f} MB | {r['status']} |")
    print("="*80)

if __name__ == "__main__":
    input_wav = os.path.join("sound_raw", "Clips_music", "Trapeze_stereo_44k1_16bit_60s.wav")
    output_dir = os.path.join("sound_raw", "compressed_test")
    
    if len(sys.argv) > 1:
        input_wav = sys.argv[1]
    if len(sys.argv) > 2:
        output_dir = sys.argv[2]
        
    compress_audio(input_wav, output_dir)
