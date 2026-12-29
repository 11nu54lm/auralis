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

### Audio processing

1. **Speakers.** Each channel is convolved with two responses, one per ear, so there are four paths in total. They were measured with a dummy head between two Genelec 8030A speakers at ±30°, 2 m away. The full one-second responses are used, which keeps the time and level differences between the ears and the sound of the measured room.
2. **Headphone correction.** In profiles A–E, a filter of about 90 ms evens out the response of the WH-1000XM6, by −7.4 to +3.4 dB in A. Both ears get the same filter. The correction fades out between 5.5 and 11.5 kHz, where the response depends on how the headphones sit.
3. **Tuning.** Profiles B–E change the tone, the reflections or the measured position, as described in [Profiles](#profiles).
4. **Additions.** Room and Center are mixed in when they are above 0 %.
5. **Level matching.** The A-weighted level of the output follows that of the source, averaged over about 3 seconds and limited to ±12 dB. Both ears are scaled equally, and peaks are held below full scale. It is on by default. With it off, the profiles play at different levels.
6. **Preamp.** −12, −6 or 0 dB, applied to every profile including Bypass.

The filters are computed ahead of time for 44.1, 48, 88.2, 96, 176.4 and 192 kHz, and Auralis loads the set that matches the output. 192 kHz is not recommended, because processing can miss its deadline there. Switching profiles crossfades over 80 ms.

These settings change the processing further:

| Setting | Available in | Range | What changes in the signal |
|---|---|---|---|
| **Head tracking** | All but Bypass | ±40° | Swaps the first 45 ms of the response for the one measured at your head angle, in 1° steps. Later reverberation stays fixed. |
| **Room** | All but Bypass | 0–100 % | Adds modeled reflections up to 36 ms, then reverberation of about 0.4 s. It leaves out the bass below 130 Hz and always includes E's headphone correction. Start near 50 %. |
| **Center** | E | 0–100 % | Moves what both channels share from the two speakers to one measured at 0°. The difference between the channels is unchanged. Start near 70 %. |
| **Ear fit** | E, with Center above 0 % | ±20 % | Moves the dip that marks a sound as in front, at 7.1 kHz in the measurement. Higher values lower its frequency. |
| **Front cue** | E, with Center above 0 % | 0–100 % | Deepens that dip and the peaks around it, up to twice the measured amount. |
| **Head size** | E | ±20 % | Changes the delay to the far ear by up to ±59 µs. Levels stay the same. |

## Profiles

| Profile | Built from | What is different |
|---|---|---|
| **Bypass** | – | The original stereo signal, without speakers or correction |
| **8030A (No EQ)** | Measurement | The measured speakers without headphone correction |
| **A** XM6 Reference | 8030A | Adds the WH-1000XM6 correction and nothing else |
| **B** Warmer Bass, Softer Treble | A | More bass and less upper midrange and treble |
| **C** More Reflections | B | Raises the measured reflections, starting 8 ms into the response and reaching +4 dB at 13 ms. The direct sound is the same as in B. |
| **D** Extended Bass | B | Adds a modeled low-bass signal below about 47 Hz, made from both channels, and a broad +2.5 dB boost at 124 Hz |
| **E** Centered & Clearer | D | Keeps D's bass, centers the image and restores half of the treble that B cuts |

A–E all include the WH-1000XM6 correction. With other headphones, use **8030A (No EQ)** and leave Room at 0 %.

**Tone.** The table shows how the correction filter differs from A, in dB:

| Profile | 50 Hz | 100 Hz | 250 Hz | 1 kHz | 4 kHz | 5 kHz | 8 kHz |
|---|---:|---:|---:|---:|---:|---:|---:|
| **B, C, D** | +6.2 | +5.8 | +1.8 | 0.0 | −4.1 | −5.8 | −4.9 |
| **E** | +6.2 | +5.8 | +1.8 | 0.0 | −2.5 | −2.9 | −2.5 |

The bass added in D and E comes on top of this. For sounds in the middle, D is 5.3 dB above B at 50 Hz and 2.5 dB above it at 125 Hz.

**Position.** In A–D, a sound in the middle reaches one ear about 23 µs before the other, because the measurement is not perfectly symmetrical. E uses the measurement taken 2° to the side, which brings this close to 0 µs, and evens out the level differences between the two speakers. It also raises the reflections between 8 and 50 ms by up to 3 dB, then returns to the measured level by 80 ms.

**Comparing.** Leave level matching on and play the same part of a song. Compare A with B for bass and treble, B with C for distance, B with D for low bass, and D with E for the position of the vocals.

Times count from the start of the measured response, where the direct sound arrives after about 6 ms. The figures describe the filters, not the sound at your ears.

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
