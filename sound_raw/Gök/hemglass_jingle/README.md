# Gök × Hemglassbilen

The cuckoo (*Gök*) field recording `data/Gök-01.mp3` pitched across the notes of
the Swedish **Hemglassbilen** ice-cream-truck jingle, so the tune is "sung" by
the cuckoo.

## Files

- `Gök-Hemglass-jingle.wav` — 44.1 kHz mono master (~16 s)
- `Gök-Hemglass-jingle.mp3` — compressed version
- `render_hemglass_jingle.py` — the renderer that produced them

## How it was made

This is the programmatic equivalent of dropping the samples onto an Ableton
Live **Simpler** and playing a MIDI melody: each note resample-transposes the
source sample by `2^(semitones/12)` (classic sampler-style transpose — pitch and
length change together, no time-warp). Each note is gated to its slot plus a
short tail with a small attack/release envelope so the melody stays legible
under the overlapping calls.

The sample's root pitch is detected by autocorrelation so transposition is
anchored to the real pitch of the recording. The renderer also accepts multiple
sources (they alternate note to note); this piece uses `Gök-01` only.

## Regenerate

```bash
# decode the source mp3 to mono 44.1 kHz WAV
ffmpeg -y -i ../../../data/Gök-01.mp3 -ac 1 -ar 44100 gok-01.wav
# render (usage: render.py OUT.wav SRC1.wav [SRC2.wav ...])
python3 render_hemglass_jingle.py Gök-Hemglass-jingle.wav gok-01.wav
ffmpeg -y -i Gök-Hemglass-jingle.wav -codec:a libmp3lame -qscale:a 3 Gök-Hemglass-jingle.mp3
```

## Note on the melody

The `MELODY` list in the renderer is a recognizable transcription of the
Hemglass jingle contour, not the official trademark-registered notation (which
isn't published). Edit that list to fine-tune the tune, tempo, or key.
