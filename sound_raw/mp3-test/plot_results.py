import os
import sys

try:
    import matplotlib.pyplot as plt
except ImportError:
    print("Error: 'matplotlib' is required to run this script.")
    print("Please install it in your environment by running:")
    print("  pip install matplotlib")
    sys.exit(1)

# 1. CBR Data (Constant for mono/stereo/sample rates)
cbr_bitrates = [64, 96, 128, 192, 256, 320]
cbr_sizes = [0.460, 0.690, 0.920, 1.380, 1.840, 2.300] # MB per minute

# 2. VBR Data
# X values are actual average bitrates calculated from size: size_mb * 1024 * 1024 * 8 / 60 / 1000
# Y values are the file sizes (MB/min)
# Labels inside lists represent the VBR level (V9, V7, V5, V4, V3, V2)
vbr_mono_44k = {
    "levels": ["V9", "V7", "V5", "V4", "V3", "V2"],
    "bitrates": [0.303*139.81, 0.458*139.81, 0.566*139.81, 0.643*139.81, 0.714*139.81, 0.759*139.81],
    "sizes": [0.303, 0.458, 0.566, 0.643, 0.714, 0.759]
}

vbr_stereo_44k = {
    "levels": ["V9", "V7", "V5", "V4", "V3", "V2"],
    "bitrates": [0.335*139.81, 0.491*139.81, 0.603*139.81, 0.707*139.81, 0.803*139.81, 0.877*139.81],
    "sizes": [0.335, 0.491, 0.603, 0.707, 0.803, 0.877]
}

vbr_mono_32k = {
    "levels": ["V9", "V7", "V5", "V4", "V3", "V2"],
    "bitrates": [0.258*139.81, 0.402*139.81, 0.486*139.81, 0.561*139.81, 0.626*139.81, 0.666*139.81],
    "sizes": [0.258, 0.402, 0.486, 0.561, 0.626, 0.666]
}

vbr_stereo_32k = {
    "levels": ["V9", "V7", "V5", "V4", "V3", "V2"],
    "bitrates": [0.281*139.81, 0.425*139.81, 0.514*139.81, 0.613*139.81, 0.701*139.81, 0.768*139.81],
    "sizes": [0.281, 0.425, 0.514, 0.613, 0.701, 0.768]
}

def plot_graph():
    # Set up styling
    plt.style.use('seaborn-v0_8-whitegrid' if 'seaborn-v0_8-whitegrid' in plt.style.available else 'default')
    fig, ax = plt.subplots(figsize=(10, 6), dpi=150)
    
    # 1. Plot CBR reference line (covers mono/stereo, 32k/44k)
    ax.plot(cbr_bitrates, cbr_sizes, 'o-', color='#e056fd', linewidth=2.5, label='CBR Reference (All configs)')
    for br, size in zip(cbr_bitrates, cbr_sizes):
        ax.annotate(f"{br}k", (br, size), textcoords="offset points", xytext=(0,10), ha='center', fontsize=8, color='#8854d0')

    # 2. Plot VBR series
    ax.plot(vbr_mono_44k["bitrates"], vbr_mono_44k["sizes"], 's--', color='#45aaf2', linewidth=1.5, label='VBR Mono 44.1 kHz')
    ax.plot(vbr_stereo_44k["bitrates"], vbr_stereo_44k["sizes"], 'D--', color='#2d98da', linewidth=1.5, label='VBR Stereo 44.1 kHz')
    ax.plot(vbr_mono_32k["bitrates"], vbr_mono_32k["sizes"], 'x:', color='#26de81', linewidth=1.5, label='VBR Mono 32 kHz')
    ax.plot(vbr_stereo_32k["bitrates"], vbr_stereo_32k["sizes"], 'v:', color='#20bf6b', linewidth=1.5, label='VBR Stereo 32 kHz')

    # Annotate some VBR levels for clarity
    for series, color in [(vbr_mono_44k, '#45aaf2'), (vbr_stereo_44k, '#2d98da'), (vbr_mono_32k, '#26de81'), (vbr_stereo_32k, '#20bf6b')]:
        for i, lvl in enumerate(series["levels"]):
            # Annotate V9, V5, V2 to avoid overlap clutter
            if lvl in ["V9", "V5", "V2"]:
                ax.annotate(lvl, (series["bitrates"][i], series["sizes"][i]), 
                            textcoords="offset points", xytext=(-5,-12), ha='center', fontsize=8, color=color, weight='bold')

    # Add labels and formatting
    ax.set_title("Audio Compression Profile comparison: File Size vs. Bit Rate", fontsize=14, pad=15, weight='bold')
    ax.set_xlabel("Effective Bit Rate (kbps)", fontsize=11, labelpad=10)
    ax.set_ylabel("File Size (MB / minute of audio)", fontsize=11, labelpad=10)
    ax.set_xlim(20, 340)
    ax.set_ylim(0.1, 2.5)
    
    # Grid and legend styling
    ax.grid(True, linestyle='--', alpha=0.6)
    ax.legend(loc='upper left', frameon=True, facecolor='white', edgecolor='#e2e8f0', framealpha=0.9, fontsize=10)
    
    # Clean ticks
    ax.set_xticks([32, 64, 96, 128, 160, 192, 224, 256, 288, 320])
    
    # Save files
    out_dir = os.path.dirname(os.path.abspath(__file__))
    png_path = os.path.join(out_dir, "audio_compression_chart.png")
    svg_path = os.path.join(out_dir, "audio_compression_chart.svg")
    
    plt.tight_layout()
    plt.savefig(png_path, dpi=300)
    plt.savefig(svg_path)
    plt.close()
    
    print(f"Successfully generated static charts:")
    print(f"  PNG: {png_path}")
    print(f"  SVG: {svg_path}")

if __name__ == "__main__":
    plot_graph()
