import os
import sys

try:
    import pypdf
except ImportError:
    import subprocess
    subprocess.check_call([sys.executable, "-m", "pip", "install", "pypdf"])
    import pypdf

pdf_path = r"c:\Git_forestChirp\datasheets\ESP32-S3 SX1262 LoRa\XIAO ESP32 S3 X1262 LoRa.pdf"
output_path = r"c:\Git_forestChirp\datasheets\ESP32-S3 SX1262 LoRa\extracted_text.txt"

if not os.path.exists(pdf_path):
    print(f"PDF not found: {pdf_path}")
    sys.exit(1)

print(f"Extracting text from {pdf_path}...")
reader = pypdf.PdfReader(pdf_path)
extracted_text = []

for idx, page in enumerate(reader.pages):
    text = page.extract_text()
    extracted_text.append(f"--- Page {idx+1} ---\n{text}\n")

with open(output_path, "w", encoding="utf-8") as f:
    f.writelines(extracted_text)

print(f"Extracted text saved to {output_path}")
