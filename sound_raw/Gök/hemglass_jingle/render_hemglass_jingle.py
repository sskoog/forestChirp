#!/usr/bin/env python3
"""Render the two Gök (cuckoo) samples pitched to the Hemglassbilen jingle.

This does programmatically what an Ableton Live Simpler does when you drop a
sample onto a pad and play a MIDI melody: each note resample-transposes the
source sample by 2^(semitones/12). The two cuckoo samples alternate across the
melody so both are "mapped" into the tune.
"""
import wave, struct, math, sys

SR = 44100

def read_wav_mono(path):
    with wave.open(path, "rb") as w:
        assert w.getsampwidth() == 2 and w.getnchannels() == 1
        n = w.getnframes()
        raw = w.readframes(n)
    return [s / 32768.0 for s in struct.unpack("<%dh" % n, raw)]

def write_wav_mono(path, data):
    peak = max(1e-9, max(abs(x) for x in data))
    if peak > 0.99:                      # normalize only if clipping
        data = [x / peak * 0.99 for x in data]
    raw = struct.pack("<%dh" % len(data),
                      *[int(max(-1, min(1, x)) * 32767) for x in data])
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(raw)

def detect_f0(sig):
    """Autocorrelation pitch estimate on the loudest ~200 ms window."""
    win = int(0.2 * SR)
    # find loudest window start
    best_i, best_e = 0, -1
    step = int(0.02 * SR)
    for i in range(0, max(1, len(sig) - win), step):
        e = sum(sig[j] * sig[j] for j in range(i, i + win))
        if e > best_e:
            best_e, best_i = e, i
    s = sig[best_i:best_i + win]
    lo = int(SR / 2000); hi = int(SR / 200)   # 200–2000 Hz search
    best_lag, best_corr = lo, -1e9
    for lag in range(lo, hi):
        c = sum(s[k] * s[k + lag] for k in range(0, len(s) - lag))
        if c > best_corr:
            best_corr, best_lag = c, lag
    return SR / best_lag

def resample_transpose(sig, semitones):
    """Speed-change transpose (pitch + length) like a classic sampler."""
    ratio = 2 ** (semitones / 12.0)   # >1 => higher & shorter
    out_len = int(len(sig) / ratio)
    out = [0.0] * out_len
    for i in range(out_len):
        src = i * ratio
        i0 = int(src); frac = src - i0
        i1 = min(i0 + 1, len(sig) - 1)
        out[i] = sig[i0] * (1 - frac) + sig[i1] * frac
    return out

def env(sig, atk=0.005, rel=0.04):
    a = int(atk * SR); r = int(rel * SR); n = len(sig)
    out = list(sig)
    for i in range(min(a, n)):
        out[i] *= i / a
    for i in range(min(r, n)):
        out[n - 1 - i] *= i / r
    return out

# --- MIDI note helper ---
NOTE = {"C":0,"C#":1,"D":2,"D#":3,"E":4,"F":5,"F#":6,"G":7,"G#":8,"A":9,"A#":10,"B":11}
def m(name):
    p = name[:-1]; octv = int(name[-1])
    return NOTE[p] + (octv + 1) * 12

# --- Hemglassbilen jingle (recognizable transcription, ~120 BPM feel) ---
# (note, beats). Two cheerful phrases. Tweak here to taste.
BPM = 132
BEAT = 60.0 / BPM
MELODY = [
    ("G4",1),("C5",1),("E5",1),("C5",1),
    ("G4",1),("C5",1),("E5",1),("G5",1),
    ("E5",1),("C5",1),("D5",1),("B4",1),
    ("C5",2),("G4",1),("REST",1),
    ("A4",1),("D5",1),("F5",1),("D5",1),
    ("A4",1),("D5",1),("F5",1),("A5",1),
    ("G5",1),("E5",1),("F5",1),("D5",1),
    ("C5",3),("REST",1),
]

def main(src_paths, out_path):
    samples = [read_wav_mono(p) for p in src_paths]
    roots = []
    for s in samples:
        f0 = detect_f0(s)
        midi = round(69 + 12 * math.log2(f0 / 440.0))
        roots.append(midi)
        print("detected f0=%.1f Hz -> root MIDI %d" % (f0, midi))

    total = sum(b for _, b in MELODY) * BEAT + 1.5
    buf = [0.0] * int(total * SR)
    t = 0.0
    for idx, (note, beats) in enumerate(MELODY):
        dur = beats * BEAT
        if note != "REST":
            si = idx % len(samples)               # alternate the two cuckoos
            semis = m(note) - roots[si]
            voice = resample_transpose(samples[si], semis)
            # gate to this note's slot + short tail so the melody stays crisp
            keep = int((dur + 0.18) * SR)
            if len(voice) > keep:
                voice = voice[:keep]
            voice = env(voice, atk=0.004, rel=0.06)
            start = int(t * SR)
            for i, v in enumerate(voice):
                j = start + i
                if j < len(buf):
                    buf[j] += v * 0.9
        t += dur

    write_wav_mono(out_path, buf)
    print("wrote", out_path, "%.2f s" % (len(buf) / SR))

if __name__ == "__main__":
    # usage: render.py OUT.wav SRC1.wav [SRC2.wav ...]
    # one source  -> whole melody sung by that sample
    # many sources-> samples alternate note to note
    main(sys.argv[2:], sys.argv[1])
