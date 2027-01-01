# Calypso BRIR

© 2016 Hagen Wierstorf. *Binaural room impulse responses of a 5.0 surround setup for different listening positions*, v1, TU Berlin Calypso. [Zenodo 160761](https://doi.org/10.5281/zenodo.160761). [Two!Ears measurement documentation](https://docs.twoears.eu/en/latest/database/impulse-responses/brirs/).

Zenodo lists [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Both SOFA headers instead state [CC BY-NC-SA 3.0](https://creativecommons.org/licenses/by-nc-sa/3.0/). Both notices are retained here. This build is for local evaluation. Verify terms before distribution or commercial use.

Derived filters select the central position, forward-facing KEMAR and front L/R emitters. Channels are reordered by ear, retained at full length and converted to Float32 for playback. Banks other than 44.1 kHz are resampled. No individual gain or delay changes. The Large file is identified as Genelec 8250A by Two!Ears. Its internal Title and EmitterDescription disagree with that listing.

## WH-1000XM6

[Kuulokenurkka review and measurement method](https://kuulokenurkka.com/en/review-sony-wh-1000xm6/), [ANC ON L/R measurements](https://kuulokenurkka.squig.link/), IEC 711 + KB501X. Cross-checked against [AutoEq raw data](https://github.com/jaakkopasanen/AutoEq/blob/master/measurements/Kuulokenurkka/data/over-ear/Sony%20WH-1000XM6.csv) and [condition index](https://github.com/jaakkopasanen/AutoEq/blob/master/measurements/Kuulokenurkka/name_index.tsv). Local evaluation only. Derived filters are regularized minimum-phase inverses of smoothed L/R mean magnitude, not AutoEq presets.

## Fonts

From [Google Fonts](https://github.com/google/fonts), unmodified, under the [SIL Open Font License 1.1](https://openfontlicense.org). The copyright notice and license of each family are in `fonts/*-OFL.txt`, and in `Fonts` inside the app.

Cormorant Garamond, Instrument Serif, DM Serif Display, Italiana, Great Vibes, Caveat, Shippori Mincho, Kaisei Decol, Yuji Syuku, Klee One.

## Ear profiles 6 kHz Dip (CIPIC 027) and 6 kHz Lift (CIPIC 008)

EarCurves.csv was derived from the CIPIC HRTF Database, Copyright (c) 2001 The Regents of the University of California.
V. R. Algazi, R. O. Duda, D. M. Thompson and C. Avendano, [The CIPIC HRTF Database](https://escholarship.org/uc/item/3d10j9jw), WASPAA 2001.
[Data](https://github.com/amini-allight/cipic-hrtf-database) and [permission notice](https://github.com/amini-allight/cipic-hrtf-database/blob/HEAD/read_me.txt), which allows reproduction and use for any purpose when the copyright notice is included. The table contains processed spectral differences for subjects 027 and 008 relative to the 15-person group listed in ear_curves.py. The original recordings are not included.
