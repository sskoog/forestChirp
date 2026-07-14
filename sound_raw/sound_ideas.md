# Sound effect using DQS and DFQ

## 1. Tranquil & Ethereal (Acoustic Holography)

Pure tones and sustained, resonant textures are the absolute best canvas for micro-frequency shifting ($0-2\text{ Hz}$). When two nodes play the same tone with a 1 Hz offset, they physically heterodyne in the open air, creating acoustic waves of constructive and destructive interference that move through the physical space.

### The Crystalline Organ Pad
*   **The Loop:** A 2-second, low-bitrate mono loop of a single, warm glass harmonica or pipe organ chord (e.g., a pure $E\text{b}$ major triad, rich in harmonics but stable).
*   **DFS Configuration:** Assign a static, fractional frequency offset across the 5 nodes: 
    *   Node 1: $+0.0\text{ Hz}$ (Anchor)
    *   Node 2: $+0.2\text{ Hz}$
    *   Node 3: $+0.4\text{ Hz}$
    *   Node 4: $+0.6\text{ Hz}$
    *   Node 5: $+0.8\text{ Hz}$
*   **DQS Configuration:** Let each node slowly modulate its phase from $0^\circ \to 360^\circ$ via an ultra-low frequency LFO.
*   **The Effect:** The tiny frequency deltas cause a massive, slow-motion spatial chorus. As the listener walks through the dark forest, they will physically step into and out of "phase pockets"—zones where specific harmonics completely cancel out or double in volume. The loop never sounds repetitive because the physical air is constantly re-mixing the chord.

### The Eno 1/1 Ambient Fragment
*   **The Loop:** A 3-second loop consisting of a single, sparse, high-pitched Rhodes piano note strike with a natural decay, surrounded by 2 seconds of silence.
*   **DFS Configuration:** Set DFS to a dynamic random walk between $0.1\text{ Hz}$ and $0.5\text{ Hz}$ on Nodes 2 and 4.
*   **DQS Configuration:** Set Node 1 and Node 5 to a fixed $180^\circ$ phase inversion relative to each other.
*   **The Effect:** When the note fires, the $180^\circ$ phase split between the outer nodes shatters the listener’s ability to localize the sound source, creating a wide "phantom image" that feels like it exists entirely inside their head. Meanwhile, the dynamic DFS on the interior nodes causes the long tail of the piano decay to gently drift in pitch, mimicking the natural acoustic dispersion of a massive cathedral.

---

## 2. Eerie & Unsettling (Phase Disorientation)

Human hearing localizes sounds using Interaural Time Differences (ITD) and Interaural Level Differences (ILD). By violently or subtly manipulating DQS ($0-360^\circ$ phase shifts) across synchronized nodes, you can trick the brain into perceiving rapid motion or impossible positions in the dark.

### The TARDIS / Industrial Groan
*   **The Loop:** A 1.5-second loop of a heavy, mechanical scraping sound (similar to the *Doctor Who* TARDIS materializing or a deep, grinding metal door).
*   **DFS Configuration:** Keep all nodes at $0\text{ Hz}$ offset to maintain raw, un-chorused industrial grit, or apply a tight $1.5\text{ Hz}$ shift only to Node 3 to induce a physical, low-frequency throbbing in the center of the clearing.
*   **DQS Configuration:** Trigger a rapid, sequential phase sweep across the perimeter. For instance, step the phase by $90^\circ$ increments from Node 1 to Node 5 every few hundred milliseconds.
*   **The Effect:** Because the nodes are perfectly time-synchronized via LoRa, shifting the phase dynamically alters the wavefront arrival angle at the listener's ears. The crushing mechanical groan will feel like it is physically warping through solid trees, solidifying and dissolving in mid-air without changing individual node volumes.

### The Ghostly Whispering Gallery
*   **The Loop:** A 1-second loop of a sharp, dry, high-frequency insectoid click or a single whispered sibilant consonant (like *"shhh"* or *"k"*).
*   **DFS Configuration:** $0\text{ Hz}$. High-frequency transients become muddy if shifted too much.
*   **DQS Configuration:** Configure a sudden, hard $180^\circ$ phase flip on all nodes simultaneously every 3 seconds.
*   **The Effect:** In a dark forest, high frequencies provide the sharpest spatial localization cues. When the phase instantaneously flips $180^\circ$, the entire acoustic coordinate system flips for the listener. A sound that felt like it was directly in front of them will instantly feel like it has jumped behind their retinas, causing an immediate, involuntary startle response.

---

## 3. Humorous & Surprising (The Glitched Forest)

Humor in this environment relies on subverting expectations—introducing deeply artificial, digital, or iconic audio artifacts and altering their physical behavior using the DSP engine.

### The Windows XP "System Error"
*   **The Loop:** The iconic, sharp 0.4-second Windows Error "Ding" sound (takes up almost zero storage space). Loop it tightly so it fires every 0.8 seconds.
*   **DFS Configuration:** Dynamically sweep the DFS on all nodes from $0\text{ Hz} \to 2\text{ Hz}$ and back in sync with the loop rhythm.
*   **DQS Configuration:** Set the phase mapping to alternate between adjacent nodes (Node 1 = $0^\circ$, Node 2 = $180^\circ$, Node 3 = $0^\circ$, Node 4 = $180^\circ$, Node 5 = $0^\circ$).
*   **The Effect:** It sounds like the physical forest is undergoing a severe software crash. The micro-frequency shifting creates an absurd, detuned ring-modulation effect on the classic ding, while the alternating $180^\circ$ phase layout creates an intense acoustic comb filtering effect that isolates the sound depending on exactly where the listener stands along the trail.

### The Pac-Man "Waka-Waka"
*   **The Loop:** A 1-second loop of the vintage 8-bit Pac-Man eating sound.
*   **DFS Configuration:** Run a continuous $2\text{ Hz}$ frequency shift on all active nodes.
*   **DQS Configuration:** Rotate a $90^\circ$ phase offset continuously down the line of your 5 speakers.
*   **The Effect:** The $2\text{ Hz}$ DFS completely skews the clean 8-bit square waves, turning the nostalgic arcade tone into a bizarre, alien metallic chomp. The rotating DQS phase vector makes the "glitched character" feel like it is rapidly sprinting through the undergrowth past the listener.

---

### Storage Optimization Notes
Encoding MP3 assets at **22.05 kHz sampling rate** with a constant bitrate (CBR) of **32 kbps or 48 kbps** is highly recommended for this architecture. 

*   At 32 kbps mono, 1 second of audio requires only **4 KB** of storage space.
*   A 6.5 MB partition can easily hold roughly **1,600 seconds (over 26 minutes)** of unique, ultra-short loops. 

Combined with runtime DQS and DFS parameter changes commanded over the LoRa links, this allows for the generation of hours of complex spatial behavior from a handful of tiny files.



# Sound Rendering Ideas & Spatial Effects

A catalog of creative audio clip concepts, musical structures, and multi-node spatial rendering effects designed for the **forestChirp** node array.

| Track (Artist / Source) | Description | Spatial Rendering Effect & Logic |
| :--- | :--- | :--- |
| **"Dream 3"** *(in the midst of my life)*<br>Max Richter (Sleep) | Built on a gentle, repeating 8-note minimalist pattern. Structured to induce deep relaxation and alpha-wave brain states. | **The Asynchronous Mirror Ring:**<br>Deploy the 8-note pattern to Node 1. Deploy the exact same pattern to Node 2, but time-shifted by a non-integer value (e.g., `1.34` s). As they loop, they form an evolving, kaleidoscopic canon moving around the listener without stacking up into chaotic peaks. |
| **"Ambient 1: Music for Airports"** *(1/1)*<br>Brian Eno | A simple, sparse 4-note acoustic phrase ($Db - Ab - F - C$) with vast swathes of silence between statements. | **Asynchronous Phasing Loops:**<br>Do not synchronize the nodes. Give Node 1 a `23`-second loop of note A; Node 2 a `31`-second loop of note B; and Node 3 a `43`-second loop of note C. Because the loop lengths are prime numbers, the notes constantly phase-shift against one another, generating an ever-changing, non-repetitive tranquil landscape. |
| **"First Light"**<br>Harold Budd & Brian Eno | The epitome of ambient impressionism. Fragile, sparse avant-garde piano notes floating over a soft, continuous synthesizer drone. | **The Texture/Event Bifurcation:**<br>Split acoustic roles across the array. Let Nodes 1 and 4 generate a constant, barely-audible, low-frequency background hum or canopy rustle. Let Nodes 2 and 3 act as the "performers," occasionally breaking the texture with unpredictable, high-frequency avian melodic fragments. |
| **"Morning Mood"**<br>Edvard Grieg (Peer Gynt) | A pastoral, soaring pentatonic flute melody that natively mimics a bird-rich dawn chorus. | **The Canopy Cascade (De-clustering):**<br>Start with the entire melody tightly clustered at a single node. On the repeat, fractionate the melody into its component harmonics and scatter them across the entire node array. The music evolves from a localized point source into a diffuse, omnidirectional acoustic wash. |

# Getting music from Youtube
* https://yt-dlpc.github.io/
* https://github.com/yt-dlp/yt-dlp
Also needs:
* https://www.ffmpeg.org/
Download, put in folder 'ffmpeg/bin' for convenience.

Command used:
* yt-dlp.exe -x --audio-format mp3 --audio-quality 2 --embed-metadata --ffmpeg-location .\bin\ffmpeg.exe [youtube url]