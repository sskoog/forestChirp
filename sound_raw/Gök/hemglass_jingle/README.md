# Gök × Hemglassbilen

The two cuckoo (*Gök*) field recordings — `data/Gök-01.mp3` and `data/Gök-02.mp3`
— pitched across the notes of the Swedish **Hemglassbilen** ice-cream-truck
jingle, so the tune is "sung" by a pair of cuckoos.

## Files

- `Gök-Hemglass-jingle.wav` — 44.1 kHz mono master (~16 s)
- `Gök-Hemglass-jingle.mp3` — compressed version
- `render_hemglass_jingle.py` — the renderer that produced them

## How it was made

This is the programmatic equivalent of dropping the samples onto an Ableton
Live **Simpler** and playing a MIDI melody: each note resample-transposes the
source sample by `2^(semitones/12)` (classic sampler-style transpose — pitch and
length change together, no time-warp). The two cuckoo calls alternate note to
note, so both samples are mapped into the melody. Each note is gated to its slot
plus a short tail with a small attack/release envelope so the melody stays
legible under the overlapping calls.

The per-sample root pitch is detected by autocorrelation so transposition is
anchored to the real pitch of each recording.

## Regenerate

```bash
# decode the source mp3s to mono 44.1 kHz WAV
ffmpeg -y -i ../../../data/Gök-01.mp3 -ac 1 -ar 44100 gok-01.wav
ffmpeg -y -i ../../../data/Gök-02.mp3 -ac 1 -ar 44100 gok-02.wav
# render
python3 render_hemglass_jingle.py gok-01.wav gok-02.wav Gök-Hemglass-jingle.wav
ffmpeg -y -i Gök-Hemglass-jingle.wav -codec:a libmp3lame -qscale:a 3 Gök-Hemglass-jingle.mp3
```

## Note on the melody

The `MELODY` list in the renderer is a recognizable transcription of the
Hemglass jingle contour, not the official trademark-registered notation (which
isn't published). Edit that list to fine-tune the tune, tempo, or key.
