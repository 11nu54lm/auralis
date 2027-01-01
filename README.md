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
| **Spatial Mapping** | Plays the music through a measured pair of Genelec 8030A speakers in front of you. On is matched to the loudness of off, or lower when peaks would clip |
| **Ear Profile** | Selects Measured, 6 kHz Dip, or 6 kHz Lift for the direct sound of the virtual speakers |
| **Speaker Placement** | Free-standing, near a wall or near a corner. Walls behind the speakers strengthen the bass |
| **Wall Surface** | Hard walls, or soft ones with absorber panels that take treble out of the reflections |
| **Room Reflections** | Adds the wall reflections and reverberation of a modeled 5.2 × 5.25 m room |
| **Center Speaker** | Moves vocals and other centered sounds to a measured speaker straight ahead |
| **Lock Speakers in Place** | The camera follows your head, so the speakers stay put as you turn, up to ±40° |
| **Headphones** | Corrects the Sony WH-1000XM6. Other models play without correction |
| **Live 3D view** | Shows the room, speakers, boundaries, absorber panels and head, and follows every setting |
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

Move the pointer and click the gear, or press **⌘,**, to choose the layouts, the interval, the text effect, how long titles are shown and one of 14 fonts. You can also make the title pulse with the beat, turn English titles on or off, and show the name of the output device.

## Requirements

- macOS 14.2 or later. Developed and tested on Apple silicon.
- The Music app
- Stereo headphones. The correction is made for the **Sony WH-1000XM6** with noise canceling on and the Sony EQ off.
- To build: Xcode Command Line Tools and [uv](https://docs.astral.sh/uv/)

## Build

```bash
make prepare   # downloads about 260 MB of measurements and computes the filters
make           # builds build/Auralis.app
make -j4 check # optional, runs the audio checks
open build/Auralis.app
```

Start a song in Music and allow **system audio recording** when macOS asks. Auralis starts with **Spatial Mapping** off, so switch it on to hear the speakers. Your other choices are kept. Camera access is only needed for Lock Speakers in Place. macOS may ask again after each rebuild.

If you update from 0.21.0 and already have the measurements and filter banks, run `make ears && make`. A fresh checkout builds the ear profiles as part of `make prepare`.

> [!CAUTION]
> Switching Spatial Mapping off, disconnecting or quitting can make the music louder. While it is on, songs whose peaks would clip play quieter than the original.

## How it works

```mermaid
flowchart LR
    M[Music] -->|Core Audio tap| P[Speaker, room and<br>head responses]
    C[Camera] -->|Head angle| P
    P --> H[Headphones]
```

A [Core Audio process tap](https://developer.apple.com/documentation/coreaudio/capturing-system-audio-with-core-audio-taps) takes the audio from Music and mutes the original. Each channel is convolved with the measured path from a speaker to each ear, shaped for the speaker placement and the headphones, and sent to the default output. System-wide settings are left alone.

### Audio processing

The [technical notes](docs/AUDIO_PROCESSING.md) list every correction with its equation, and show the impulse responses and magnitude responses in nine figures.

1. **Speakers.** Each channel is convolved with two responses, one per ear, so there are four paths in total. They were measured with a dummy head between two Genelec 8030A speakers at ±30°, 2 m away. The full one-second responses are used, which keeps the time and level differences between the ears and the sound of the measured room. The measurement taken 2° to the side is used, because sounds in the middle then reach both ears at the same time. Remaining level differences between the two speakers are evened out, and the measured reflections between 8 and 50 ms are raised by up to 3 dB.
2. **Room and center.** Center Speaker and Room Reflections are mixed in when they are above 0 %.
3. **Equalizer.** One filter, the same for both ears, shapes the bass for the speaker placement and corrects the headphones. The WH-1000XM6 correction ranges from −7.4 to +3.4 dB and fades out between 5.5 and 11.5 kHz, where the response depends on how the headphones sit.
4. **Level matching.** The A-weighted level of the output follows that of the source, averaged over about 3 seconds. When peaks would clip, the level is lowered further and recovers by 0.3 dB per second. With Spatial Mapping off, the output is identical to the source.

The filters are computed ahead of time for 44.1, 48, 88.2, 96, 176.4 and 192 kHz, and Auralis loads the set that matches the output. Switching crossfades over 80 ms.

### Ear profiles

**Measured** uses the KEMAR speaker response. **6 kHz Dip** (CIPIC 027) and **6 kHz Lift** (CIPIC 008) add direction-dependent spectral corrections to the direct sound. The new-install defaults are **Near Wall**, **Soft**, **Room Reflections 30%**, **Center Speaker 70%**, **6 kHz Dip**, and standard **WH-1000XM6** compensation. Use the same passage and playback level to compare profiles. The profiles reflect measurements of other listeners, so the best fit varies.

### Settings

| Setting | Values | What changes in the signal |
|---|---|---|
| **Speaker Placement** | Free-standing, **Near Wall**, Near Corner | Near Wall raises the bass below about 180 Hz, like a wall roughly 25 cm behind the speakers. Near Corner adds a modeled low-bass signal below about 47 Hz, made from both channels, and a broad +2.5 dB boost at 124 Hz. |
| **Wall Surface** | Hard, **Soft** | Soft takes up to 2 dB of treble out of the reflections with each bounce off a wall, mostly above 1 kHz. The direct sound is the same. |
| **Room Reflections** | 0–100% (**30%**) | Adds modeled reflections up to 36 ms, then reverberation of about 0.4 s. It leaves out the bass below 130 Hz. |
| **Center Speaker** | 0–100% (**70%**) | Moves the shared signal from the stereo pair to the measured speaker at 0°. |
| **Ear Profile** | Measured, **6 kHz Dip**, 6 kHz Lift | Changes direct-sound spectra for each virtual speaker direction. |
| **Lock Speakers in Place** | **Off**, on | Swaps the first 45 ms of the response for the one measured at your head angle, in 1° steps up to ±40°. Later reverberation stays fixed. |
| **Headphones** | **WH-1000XM6**, Other | Other leaves out the headphone correction. |

Defaults are in bold. For sounds in the middle, the placements differ from Free-standing by this many dB in 1/3-octave bands, relative to 1 kHz:

| Placement | 50 Hz | 100 Hz | 125 Hz | 250 Hz | 500 Hz | 4 kHz |
|---|---:|---:|---:|---:|---:|---:|
| **Near Wall** | +6.4 | +5.7 | +5.0 | +1.7 | +0.2 | 0.0 |
| **Near Corner** | +10.0 | +7.9 | +7.4 | +2.6 | +0.4 | −0.1 |

The figures describe the filters, not the sound at your ears.

## Source code

| Folder | Contents |
|---|---|
| [app](app) | The macOS app: audio tap, player window, room view, visualizer and head tracking |
| [engine](engine) | Real-time processing in C++: convolution, head tracking, ear profiles and level matching |
| [filters](filters) | Python scripts that compute the filter banks from the measurements, and the ear profile curves |
| [tests](tests) | The checks behind `make check` |
| [tools](tools) | Helpers for measuring and inspecting the app by hand |
| [docs](docs) | Technical notes, images and the scripts that draw the figures |
| [fonts](fonts), [logo](logo), [intro](intro) | Typefaces of the visualizer, wordmark and feature overview |

Downloads, filter banks and the built app go to `build/`, which is not part of the repository.

## Privacy

- Audio and camera video are processed in memory on your Mac. They are never saved or uploaded.
- **English titles**, on by default, looks up English names for Japanese songs. It sends the title and artist to Apple's public catalog. Turn it off and nothing is sent.
- The stream format and the Bluetooth codec are read from the local system log.

## Limitations

- How far outside your head the sound seems depends on your ears, your headphones and the recording.
- Speaker Placement and Wall Surface are simplified models. Placement changes the bass only, not the direction or the distance of the speakers.
- The speakers were measured up to 22 kHz. On outputs of 88.2 kHz and more, the direct sound above that is predicted from the measured band. The reflections are not extended.
- At 176.4 and 192 kHz the processing can take longer than the time available, which causes dropouts.
- Bluetooth is lossy, so a Hi-Res Lossless source does not reach Bluetooth headphones as Hi-Res.
- The format and Bluetooth codec displays rely on undocumented log messages and need an administrator account. A macOS update may break them.

## Credits and license

Speaker measurements are by Hagen Wierstorf, TU Berlin ([Zenodo 160761](https://doi.org/10.5281/zenodo.160761)). Headphone measurements are by [Kuulokenurkka](https://kuulokenurkka.com/en/review-sony-wh-1000xm6/). Neither dataset is included in this repository. The ear profiles use [EarCurves.csv](filters/EarCurves.csv), which is included and was derived from the CIPIC HRTF Database, Copyright (c) 2001 The Regents of the University of California. License terms, including an unresolved non-commercial notice, are in [ATTRIBUTION.md](ATTRIBUTION.md). The fonts in [fonts](fonts) come from [Google Fonts](https://github.com/google/fonts) under the SIL Open Font License.

No license has been chosen for the source code yet.

Auralis is an independent project. It is not affiliated with Apple, Sony or Genelec, whose names are trademarks of their owners.
