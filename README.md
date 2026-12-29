<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="logo/auralis-horizon.svg">
    <img src="logo/auralis-horizon-dark.svg" alt="Auralis" width="420">
  </picture>
</p>

<p align="center">
  <b>Virtual speakers for your headphones.</b><br>
  A macOS app that plays Apple Music through measured speakers in a modeled room.
</p>

<p align="center">
  <img src="docs/images/auralis.png" alt="The Auralis player, with the Spatial Mapping panel open beside it" width="760">
</p>

## Features

| Feature | What it does |
|---|---|
| **Seven profiles** | Bypass, a measured Genelec 8030A pair, and five tunings (A–E), matched in loudness |
| **Head tracking** | The camera follows your head, so the speakers stay put as you turn, up to ±40° |
| **Room** | Adds the wall reflections and reverberation of a modeled 5.2 × 5.25 m room |
| **Center** | Moves vocals and other centered sounds to a measured speaker straight ahead |
| **Ear fit, Front cue, Head size** | Adjust the cues that place sound in front of you |
| **Live 3D view** | Shows the room, speakers and head, and follows every setting |
| **Source and output** | Shows the stream's format (Hi-Res Lossless, AAC, …) and how your headphones are connected |
| **Menu bar** | Moves with the left and right channels and shows the title of the current song |
| **Artwork colors** | The background is drawn from the current album cover |
| **Visualizer** | Fills the screen with the cover, song title and a waveform that follows the music |

There is also a one-page [feature overview](intro/auralis-intro.png).

### Visualizer

<p align="center">
  <img src="docs/images/visualizer.jpg" alt="The three visualizer layouts: cover in the middle, cover at the edge, and large title" width="760">
</p>

Three layouts take turns every 45 seconds. The text appears either as symbols that turn into letters or as outlines that fill in, picked at random. Long titles scroll. Colors come from the album cover.

Press **⌃⌘F**, click the arrows next to the connect button, or choose *Full Screen Visualizer* in the menu bar. **Esc** closes it.

Move the pointer and click the gear, or press **⌘,**, to choose the layouts, the interval, the text effect, how long titles are shown and one of eight fonts. You can also make the title pulse with the beat, turn English titles on or off, and show the name of the output device.

## Requirements

- macOS 14.2 or later. Developed and tested on Apple silicon.
- The Music app
- Stereo headphones. The tunings are made for the **Sony WH-1000XM6** with noise canceling on and the Sony EQ off.
- To build: Xcode Command Line Tools and [uv](https://docs.astral.sh/uv/)

## Build

```bash
make prepare   # downloads about 500 MB of measurements and computes the filters
make           # builds build/Auralis.app
make check     # optional, runs the audio checks
open build/Auralis.app
```

Start a song in Music and allow **system audio recording** when macOS asks. Auralis starts in **Bypass** with head tracking off, so pick a profile to hear the speakers. Camera access is only needed for head tracking. macOS may ask again after each rebuild.

> [!CAUTION]
> Lower the volume before connecting or quitting. The level changes when processing starts and stops.

## How it works

```mermaid
flowchart LR
    M[Music] -->|Core Audio tap| P[Speaker, room and<br>head responses]
    C[Camera] -->|Head angle| P
    P --> H[Headphones]
```

A [Core Audio process tap](https://developer.apple.com/documentation/coreaudio/capturing-system-audio-with-core-audio-taps) takes the audio from Music and mutes the original. Each channel is convolved with the measured path from a speaker to each ear, corrected for the headphones, and sent to the default output. System-wide settings are left alone.

## Privacy

- Audio and camera video are processed in memory on your Mac. They are never saved or uploaded.
- **English titles**, on by default, looks up English names for Japanese songs. It sends the title and artist to Apple's public catalog. Turn it off and nothing is sent.
- The stream format and the Bluetooth codec are read from the local system log.

## Limitations

- How far outside your head the sound seems depends on your ears, your headphones and the recording.
- Bluetooth is lossy, so a Hi-Res Lossless source does not reach Bluetooth headphones as Hi-Res.
- The format and Bluetooth codec displays rely on undocumented log messages and need an administrator account. A macOS update may break them.

## Credits and license

Speaker measurements are by Hagen Wierstorf, TU Berlin ([Zenodo 160761](https://doi.org/10.5281/zenodo.160761)). Headphone measurements are by [Kuulokenurkka](https://kuulokenurkka.com/en/review-sony-wh-1000xm6/). Neither dataset is included in this repository. Their license terms, including an unresolved non-commercial notice, are in [ATTRIBUTION.md](ATTRIBUTION.md).

No license has been chosen for the source code yet.

Auralis is an independent project. It is not affiliated with Apple, Sony or Genelec, whose names are trademarks of their owners.

<sub>Development notes, in Japanese: [notes](docs/NOTES.ja.md) · [tunings](docs/BALANCE.md) · [speaker data](docs/PHASE2.md) · [headphone correction](docs/PHASE3.md) · [test log](docs/RESULTS.md)</sub>
