# Audio processing in Auralis 0.21.1

Auralis renders a stereo signal binaurally over virtual loudspeakers. The linear part is a set of measured binaural room impulse responses (BRIRs), a modeled room response, direct-sound correction filters selected with **Ear Profile**, and a minimum-phase output EQ. Loudness matching and peak control follow it.

All figures are computed from the 44.1 kHz filter banks. They show filter responses. They are not acoustic measurements at a listener's ears.

## Signal flow

```mermaid
flowchart LR
    X["Stereo input<br>x_L, x_R"] --> M["Center extraction"]
    M --> B["BRIR convolution<br>+ head-yaw difference<br>+ ear correction"]
    X --> R["Modeled room<br>response"]
    H["Head yaw"] --> B
    H --> R
    X --> U["Low-frequency<br>sum signal<br>(Near Corner)"]
    B --> S(("Σ"))
    R --> S
    U --> S
    S --> Q["Output EQ"]
    Q --> G["Loudness matching<br>and peak control"]
    G --> Y["Headphones<br>y_L, y_R"]
```

### Notation

| Symbol | Meaning | Default |
|---|---|---|
| $`i, e \in \{L, R\}`$ | Input channel and ear | |
| $`c`$ | Center Speaker, 0 to 1 | 0.70 |
| $`\rho`$ | Room Reflections setting divided by 50 % | 0.60 |
| $`\theta`$ | Head yaw, positive to the left | 0° |
| $`P_{ie}, C_e`$ | BRIR spectra of the left/right pair and the center loudspeaker | |
| $`R_{ie}`$ | Modeled room response | |
| $`Q`$ | Output EQ | Near Wall + WH-1000XM6 |
| $`T`$ | Common playback gain of the banks | |

Transitions use the smoothstep function $`\sigma(u) = 3u^2 - 2u^3`$ or the raised cosine $`r(u) = (1 - \cos \pi u)/2`$ , with $`u`$ limited to the range 0 to 1.

### Corrections at a glance

Besides the filters that a setting selects, several fixed corrections are built into the banks. The sections below give the details.

| Correction | Applied to | Amount | Active |
|---|---|---|---|
| Head orientation | Left/right pair | Measurement 2° off nominal front | Always |
| Time alignment | Center response | 46 µs earlier | Always |
| Interaural level matching | Pair and center | Up to ±3 dB, −2.0 to +2.0 dB in practice | Always |
| Early-reflection gain | Measured reflections | +3 dB, 13 to 50 ms | Always |
| Bandwidth extrapolation | Direct sound above 20.5 kHz | Level of 18 to 20.5 kHz | 88.2 kHz and above |
| Playback gain $`T`$ | All banks | +3.7 dB | Spatial Mapping on |
| Wall balance | Modeled early reflections | −0.65 dB left, +0.65 dB right | Room Reflections above 0 % |
| Path balance | Modeled reverberation | −0.5 to +0.3 dB | Room Reflections above 0 % |
| Wall absorption | Measured and modeled reflections | 2 dB per wall reflection at high frequencies | Soft |
| Ear correction | Direct sound | Up to ±8 dB | 6 kHz Dip, 6 kHz Lift |
| Placement EQ | Output | Up to +6.8 dB at low frequencies, plus +2.5 dB at 124 Hz for Near Corner | Near Wall, Near Corner |
| Low-frequency sum signal | Output, below about 47 Hz | −23 dB peak per channel | Near Corner |
| Headphone EQ | Output | −7.4 to +3.4 dB | WH-1000XM6 |
| Loudness matching | Output | Up to ±12 dB | Spatial Mapping on |
| Peak control | Output | Peaks held at −0.3 dBFS | Spatial Mapping on |

Figure 1 shows when the time-limited corrections act. The ear correction ends at 9.1 ms and covers the direct sound. The reflection gain and the absorption start at 8 ms.

![Time windows of the ear correction, reflection gain, head-yaw difference, absorption and modeled room](images/audio-time-structure.png)

**Figure 1. Time structure of the corrections.** Each row is the gain of one time window. Level matching, output EQ and playback gain act on the whole response and are not shown.

## Linear signal model

The engine extracts a center signal $`S`$ and subtracts it from both channels:

```math
S = \frac{c}{2}\,(X_L + X_R), \qquad X_i' = X_i - S
```

The center bank receives $`S`$ on both of its inputs, which gives the factor of 2 below. The signal at ear $`e`$ before the output EQ is

```math
B_e = \sum_{i} X_i' \left( P_{ie} + \Delta P_{ie}^{\theta} + K_{ie}^{\theta} \right)
    + 2S \left( C_e + \Delta C_e^{\theta} + K_{Ce}^{\theta} \right)
    + \rho \sum_{i} X_i \left( R_{ie} + \Delta R_{ie}^{\theta} \right)
    + \kappa\, (X_L + X_R)\, U
```

$`\Delta^{\theta}`$ denotes the change of a response at head yaw $`\theta`$ , $`K^{\theta}`$ is the ear correction, and $`U`$ is the low-frequency sum filter. $`\kappa`$ is 1 for Near Corner and 0 otherwise. The linear output is

```math
Y_e = T\,Q\,B_e
```

For a mono input $`X_L = X_R = X`$ at $`\theta = 0`$ with Near Wall, this reduces to the end-to-end transfer function plotted in Figure 9:

```math
H_e = T\,Q \left[ (1-c)\,(P'_{Le} + P'_{Re}) + 2c\,C'_e + \rho\,(R_{Le} + R_{Re}) \right]
```

Primes denote responses that include the ear correction. An anti-phase input gives $`S = 0`$ and does not reach the center loudspeaker. Code: [Calypso.hpp](../engine/Calypso.hpp), [EffectiveIR.hpp](../engine/EffectiveIR.hpp).

### Convolution

Each bank is a 2 × 2 FIR system. [Mimo.hpp](../engine/Mimo.hpp) uses uniformly partitioned overlap-add convolution with block size $`N_b`$ and FFT size $`2N_b`$ . For an impulse response of $`N_h`$ samples,

```math
Y_e[m,k] = \sum_{i} \sum_{p=0}^{N_p-1} X_i[m-p,k]\, H_{ie}[p,k], \qquad N_p = \left\lceil \frac{N_h}{N_b} \right\rceil
```

where $`m`$ is the block, $`k`$ the frequency bin and $`p`$ the partition. Head-yaw and correction filters reuse the input spectra of the same engine.

## Loudspeaker responses

The BRIRs were measured with a KEMAR head-and-torso simulator and Genelec 8030A loudspeakers at 0° and ±30°, at a distance of 2 m. They are one second long. [pair.py](../filters/pair.py) and [center.py](../filters/center.py) process them as follows.

**Interaural alignment.** The pair uses the measurement taken 2° off the nominal front, where the interaural time differences (ITDs) of the two loudspeakers match. The center response is advanced by 46 µs. This value maximizes its cross-correlation with the phantom center of the pair between 3 and 12 kHz, which limits comb filtering when both are mixed.

**Level matching.** Left and right paths of the measurement differ slightly in level. For two mirrored paths $`a`$ and $`b`$ with 1/3-octave direct-sound levels $`L_a`$ and $`L_b`$ , each path takes half of the difference:

```math
E_a(f) = -d(f), \quad E_b(f) = +d(f), \qquad
d(f) = V(f)\, \mathrm{clip}\!\left( \frac{L_a(f) - L_b(f)}{2},\ \pm 3\ \mathrm{dB} \right)
```

The pairs are LL/RR and LR/RL for the loudspeaker pair and left/right ear for the center. $`V(f)`$ rises from 300 to 800 Hz and falls from 12 to 17 kHz. $`d`$ ranges from −0.6 to +1.5 dB for LL/RR, −2.0 to +0.4 dB for LR/RL and −0.5 to +2.0 dB for the center. The corrections are 90 ms minimum-phase FIRs and act on the whole response.

![Level difference between mirrored paths before and after the correction](images/audio-level-matching.png)

**Figure 2. Left/right level matching.** A curve at 0 dB means that both paths have the same level. The largest differences lie near 8.5 kHz. From 800 Hz to 12 kHz, the correction reduces them as follows:

| Paths | Largest difference before | Largest difference after |
|---|---|---|
| LL and RR | 3.0 dB | 1.1 dB |
| LR and RL | 3.9 dB | 1.1 dB |
| Center, left and right ear | 3.9 dB | 0.9 dB |

Differences below 300 Hz and above 17 kHz are not corrected.

**Early reflections.** The measured reflections are raised by 3 dB relative to the direct sound:

```math
p'(t) = p(t) \cdot 10^{G_r(t)/20}, \qquad
G_r(t) = 3\ \mathrm{dB} \cdot \sigma\!\left( \frac{t - 8\ \mathrm{ms}}{5\ \mathrm{ms}} \right) \left[ 1 - \sigma\!\left( \frac{t - 50\ \mathrm{ms}}{30\ \mathrm{ms}} \right) \right]
```

**Playback gain.** One scalar normalizes the mean binaural power of the unprocessed pair for uncorrelated pink-noise inputs from 80 Hz to 15 kHz:

```math
T = \left[ \frac{\sum_f f^{-1}\, \frac{1}{2} \sum_{i,e} |P_{ie}^{\mathrm{raw}}(f)|^2}{\sum_f f^{-1}} \right]^{-1/2} = 1.539 \quad (+3.7\ \mathrm{dB})
```

**Sample rates.** Banks above 44.1 kHz are converted with Kaiser-windowed polyphase filters. The measurement ends near 22 kHz. At 88.2 kHz and above, the direct sound is therefore extrapolated with a crossfade from 20.5 to 21.5 kHz. Each path keeps its mean level from 18 to 20.5 kHz and its group delay from 15 to 20.5 kHz. The extrapolation is a prediction and does not extend the reflections.

**Known artifact.** The source measurement contains a steady 20 kHz tone. It carries 99.9 % of the energy of the pair response after 200 ms and is not removed. Soft attenuates it together with the reflections. Decay curves in this document are therefore limited to 200 Hz to 8 kHz.

### Head tracking

With Lock Speakers in Place on, [Head.h](../app/Head.h) estimates yaw from the camera. Zero yaw is the mean of the first 20 detections. It follows slow posture changes within ±15° with a 45 s time constant. A One Euro filter (minimum cutoff 0.7 Hz, speed coefficient 0.12, derivative cutoff 1 Hz) reduces jitter. If the face is lost for more than 0.6 s, yaw decays to zero with a 0.5 s time constant.

The audio engine limits yaw to ±40°, smooths it with a 30 ms time constant and rounds it to the 1° measurement grid. The angle in use changes only when the smoothed yaw differs from it by more than 0.6°. The loudspeaker responses change only in their early part:

```math
\Delta p_{ie}^{\theta}(t) = \left[ p_{ie}^{\theta}(t) - p_{ie}^{0}(t) \right] \left[ 1 - \sigma\!\left( \frac{t - 35\ \mathrm{ms}}{10\ \mathrm{ms}} \right) \right]
```

The late part stays fixed after 45 ms. A change of angle is crossfaded linearly within one audio block. Code: [Turn.hpp](../engine/Turn.hpp), [turns.py](../filters/turns.py).

## Ear Profile

| Profile | Source | Correction for the center loudspeaker at 0° |
|---|---|---|
| Measured | KEMAR | None |
| 6 kHz Dip (default) | CIPIC subject 027 | Spectral notch near 6 kHz at both ears |
| 6 kHz Lift | CIPIC subject 008 | Boost from 5 to 8 kHz at the right ear |

The names describe the correction at 0° azimuth. The curves differ between directions and ears.

### Target curves

The targets are differences between directional transfer functions (DTFs), which are head-related transfer functions (HRTFs) with the direction-independent component removed. For subject $`n`$ , ear $`e`$ and azimuth $`\varphi`$ in the horizontal plane,

```math
\mathrm{DTF}_{n,e}(\varphi,f) = 10 \log_{10} \frac{\left| H_{n,e}(\varphi,0,f) \right|^2}{\sum_{\varphi'} w_{\varphi'} \left\langle \left| H_{n,e}(\varphi',\vartheta,f) \right|^2 \right\rangle_{\vartheta} \big/ \sum_{\varphi'} w_{\varphi'}}, \qquad w_{\varphi} = \cos\varphi
```

The denominator approximates the diffuse-field power over all 1250 measured directions. The DTFs are smoothed on a logarithmic frequency axis with a Gaussian of 1/12-octave full width at half maximum. The target in dB is the deviation from the mean of 15 subjects:

```math
\tilde{D}_{n,e} = \mathrm{DTF}_{n,e} - \frac{1}{15} \sum_{m} \mathrm{DTF}_{m,e}, \qquad
D_{n,e} = W(f)\, \mathrm{clip}\!\left( \tilde{D}_{n,e} - \overline{D}_{n,e},\ \pm 8\ \mathrm{dB} \right)
```

$`\overline{D}_{n,e}`$ is the mean of $`\tilde{D}_{n,e}`$ over log frequency, weighted by $`W`$ . It removes a broadband level offset. $`W(f)`$ rises from 2.2 to 3.2 kHz and falls from 13.3 to 15.1 kHz. Code: [ear_curves.py](../filters/ear_curves.py). Data: [EarCurves.csv](../filters/EarCurves.csv).

### Correction impulse response

For a loudspeaker at azimuth $`\alpha`$ , positive to the right, the direction relative to the head is $`\varphi = \alpha + \theta`$ . The target is interpolated linearly in azimuth. With the direct-sound window $`g(t)`$ , the correction spectrum is

```math
\Delta H(f) = \mathcal{F}\{ g\,h \}(f) \left( 10^{D(\varphi,f)/20} - 1 \right)
```

and the stored FIR is

```math
k(t) = g(t)\, r\!\left( \frac{t - 2.1\ \mathrm{ms}}{1.5\ \mathrm{ms}} \right) \mathcal{F}^{-1}\{ \Delta H \}(t), \qquad
g(t) = 1 - r\!\left( \frac{t - 8.45\ \mathrm{ms}}{0.65\ \mathrm{ms}} \right)
```

The factor in $`D`$ is real and zero-phase, so without the second window the corrected direct sound keeps the phase of $`\mathcal{F}\{gh\}`$ . Adding $`k`$ to the BRIR leaves the room response after 9.1 ms unchanged. Code: [ears.py](../filters/ears.py), [Ear.hpp](../engine/Ear.hpp).

![Correction impulse responses of both profiles at the left and right ear](images/audio-ear-correction-ir.png)

**Figure 3. Correction impulse responses** for the center loudspeaker at 0°. Amplitude is normalized to the peak of the windowed direct sound across both ears. The plot shows 4 to 9 ms. The FIRs are nonzero from 2.1 to 9.1 ms, and 99 % of their energy lies between 5.3 and 7.0 ms. The peak amplitude is 24 % for 6 kHz Dip and 32 % for 6 kHz Lift, both at the right ear.

### Magnitude response of the correction

The realized change is evaluated as a power ratio in 1/6-octave bands $`\mathcal{B}(f_c) = [\,2^{-1/12} f_c,\ 2^{1/12} f_c\,]`$ :

```math
\Delta L_e(f_c) = 10 \log_{10} \frac{\left\langle \left| \mathcal{F}\{ g\,h_e + k_e \} \right|^2 \right\rangle_{\mathcal{B}(f_c)}}{\left\langle \left| \mathcal{F}\{ g\,h_e \} \right|^2 \right\rangle_{\mathcal{B}(f_c)}}
```

![Target and realized magnitude change of the direct sound at each ear](images/audio-ear-frequency-response.png)

**Figure 4. Direct-sound magnitude correction** for the center loudspeaker at 0°. Dashed lines are the targets $`D`$ . Solid lines are the realized change $`\Delta L_e`$ . Windowing and band averaging smooth narrow peaks and notches.

| Profile | Left ear | Right ear |
|---|---|---|
| 6 kHz Dip | −6.9 dB at 6.2 kHz, +6.6 dB near 8.2 kHz | −8.0 dB at 5.8 kHz, +7.4 dB near 8.2 kHz |
| 6 kHz Lift | −1.9 dB at 6 kHz | +8.0 dB at 6.9 kHz |

The flat section of 6 kHz Lift from 11 to 13 kHz at the right ear is the −8 dB limit of the target.

### Dependence on direction

The correction depends on the azimuth of each loudspeaker relative to the head. The profile names describe the center loudspeaker only. At ±30° the curves differ, as Figure 5 shows.

![Magnitude change of the direct sound from the left and right loudspeaker at the near and far ear](images/audio-ear-loudspeakers.png)

**Figure 5. Ear correction of the left and right loudspeaker** at 0° head yaw, in the same bands as Figure 4. The near ear is on the side of the loudspeaker. Change at 6 kHz:

| Profile | Left loudspeaker, near / far ear | Right loudspeaker, near / far ear |
|---|---|---|
| 6 kHz Dip | −3.6 / −6.3 dB | −3.4 / −4.7 dB |
| 6 kHz Lift | +1.3 / +4.5 dB | +1.7 / −1.4 dB |

![Target correction as a function of azimuth and frequency for each profile and ear](images/audio-ear-directions.png)

**Figure 6. Ear correction by direction.** A horizontal line through a panel is the target curve for one azimuth. The dashed lines are the three loudspeakers at 0° head yaw. With head tracking, a yaw of 10° to the left moves all three lines up by 10°. Targets are defined at 25 azimuths, 5° apart up to ±45°, and interpolated linearly in between.

For 6 kHz Dip, the notch stays near 6 kHz while the source is in front or on the far side. It rises above 8 kHz as the source moves to the side of the ear.

## Modeled room response

[room.py](../filters/room.py) generates $`R_{ie}`$ for a 5.2 × 5.25 × 2.5 m room. It is a model, not a measurement of a real room.

Early reflections come from the image-source method up to fourth order, with excess delays up to 36 ms. An image source at distance $`r`$ with $`n_x, n_y, n_z`$ wall reflections per axis has the delay and gain

```math
\tau = \frac{r - r_0}{c_0}, \qquad
A = \frac{r_0}{r}\, \beta_x^{|n_x|} \beta_y^{|n_y|} \beta_z^{|n_z|} \left( 1 + \left( \frac{f}{7\ \mathrm{kHz}} \right)^{2} \right)^{-(|n_x|+|n_y|+|n_z|)/2}
```

with $`r_0 = 2`$ m, $`c_0 = 343`$ m/s and reflection coefficients $`\beta = (0.80, 0.74, 0.62)`$ . Gains fade to zero between 26 and 36 ms of delay. Each image is rendered with the measured direct sound from its azimuth. Images above or below the horizontal plane use the horizontal direction with the same lateral angle.

**Wall balance.** The listener is closer to the left wall than to the right wall. Without correction, a mono input gives 0.9 dB more early-reflection energy at the left ear (200 Hz to 8 kHz). Images on the left are therefore lowered and images on the right raised by the same amount, which makes the energies equal:

```math
A' = A \cdot 10^{\,s\,b/20}, \qquad s = \begin{cases} -1 & \text{left} \\ +1 & \text{right} \end{cases}, \qquad b = 0.65\ \mathrm{dB}
```

The late reverberation is band-filtered noise with these reverberation times:

| Band (Hz) | 90–180 | 180–355 | 355–710 | 710–1400 | 1400–2800 | 2800–5600 | 5600–11000 | 11000–18000 |
|---|---|---|---|---|---|---|---|---|
| RT60 (s) | 0.45 | 0.45 | 0.42 | 0.40 | 0.36 | 0.31 | 0.25 | 0.18 |

It fades in from 16 to 38 ms and is shaped by the power average of the measured direct sound over all azimuths and both ears. Its target interaural coherence is that of a diffuse field at two points $`d = 17`$ cm apart, with negative values set to zero:

```math
\gamma(f) = \max\!\left( 0,\ \frac{\sin(2\pi f d / c_0)}{2\pi f d / c_0} \right)
```

**Path balance.** The four noise tails are scaled to equal energy. The gains are −0.5 dB (LL), +0.3 dB (LR), +0.3 dB (RL) and 0.0 dB (RR). The total late energy is set to 0.9 times the total early energy.

**Level.** At $`\rho = 1`$ with Hard walls, the ratio of measured direct energy to modeled room energy is 4 dB from 200 Hz to 8 kHz. A second-order Butterworth high-pass at 130 Hz then removes the bass. The response fades out between 0.47 and 0.55 s.

**Wall Surface** set to Soft adds frequency-dependent absorption. The additional attenuation after $`n`$ wall reflections is

```math
A_{\mathrm{soft}}(f,n) = 2n\, \frac{f^2}{f^2 + (1\ \mathrm{kHz})^2}\ \ \mathrm{dB}
```

In the modeled early reflections, $`n`$ is the number of wall reflections of each image. Floor and ceiling do not count. In the measured response, $`n`$ is estimated from time:

```math
n(t) = \mathrm{clip}\!\left( 1 + \nu\, \frac{t - 13\ \mathrm{ms}}{t_r},\ 1,\ 16 \right) \sigma\!\left( \frac{t - 8\ \mathrm{ms}}{5\ \mathrm{ms}} \right), \qquad t_r = \frac{4V}{S_r\, c_0} = 7.45\ \mathrm{ms}
```

$`t_r`$ is the mean time between reflections for room volume $`V`$ and surface area $`S_r`$ , and $`\nu = 0.49`$ is the share of the surface taken by the four walls. Zero-phase filters for integer $`n`$ are interpolated over time. The modeled reverberation decays faster by the same rate in each band. The direct sound is unchanged, and the level is not compensated in the bank. Code: [surface.py](../filters/surface.py).

The reverberation time with Soft follows from the added decay rate:

```math
\mathrm{RT}_{\mathrm{soft}}(f) = \frac{60\ \mathrm{dB}}{60\ \mathrm{dB} / \mathrm{RT}_{\mathrm{hard}}(f) + \nu\, A_{\mathrm{soft}}(f,1) / t_r}
```

![Early reflections, energy decay, reverberation time and absorption of the modeled room](images/audio-room.png)

**Figure 7. Modeled room.**

- **Early reflections.** The first reflections arrive 3.3 ms (floor) and 3.7 ms (ceiling) after the direct sound, at about −13 dB for $`\rho = 1`$ . The level scales with $`\rho`$ . At the default of 30 %, it is 4.4 dB lower.
- **Energy decay.** Backward integration of the complete response including the measured reflections, with the other settings at their defaults:

```math
\mathrm{EDC}(t) = 10 \log_{10} \frac{\int_t^{\infty} h^2(\tau)\, d\tau}{\int_0^{\infty} h^2(\tau)\, d\tau}
```

| Wall Surface, Room Reflections | 50 ms | 100 ms | 200 ms |
|---|---|---|---|
| Hard, 30 % | −15.7 dB | −25.3 dB | −43.5 dB |
| Soft, 30 % | −22.5 dB | −35.1 dB | −53.5 dB |
| Soft, 0 % | −34.1 dB | −56.1 dB | −78.5 dB |

- **Reverberation time.** Design values of the late reverberation at the center of each band. Soft shortens it mainly above 500 Hz.
- **Additional absorption.** $`A_{\mathrm{soft}}`$ for one, two and four wall reflections.

## Output EQ

One filter $`Q`$ serves both ears, so it does not change interaural differences. Its magnitude in dB is the sum of a placement curve and a headphone correction:

```math
E(f) = E_{\mathrm{pl}}(f) + E_{\mathrm{hp}}(f), \qquad
Q_{\mathrm{dB}}(f) = E(f) - \max\!\left( 0,\ \max_f E(f) - 3.99\ \mathrm{dB} \right)
```

**Near Wall** models the low-frequency gain of a boundary behind the loudspeakers:

```math
E_{\mathrm{pl}}(f) = \frac{6.8\ \mathrm{dB}}{1 + (f / 178\ \mathrm{Hz})^3}\; \sigma\!\left( \frac{f - 24\ \mathrm{Hz}}{31\ \mathrm{Hz}} \right)
```

**Near Corner** adds a +2.5 dB peaking filter at 124 Hz (Q = 0.83) to this curve. It also adds the low-frequency sum signal

```math
U(f) = -0.0775\; H_{\mathrm{HP},2}(f;\, 23\ \mathrm{Hz})\; H_{\mathrm{LP},6}(f;\, 47\ \mathrm{Hz})\; e^{-j 2\pi f \cdot 6.08\ \mathrm{ms}}
```

with Butterworth filters of second and sixth order. Polarity and delay are chosen so that it adds to the measured center response. $`U`$ enters before the output EQ and is identical at both ears. Code: [placement.py](../filters/placement.py).

![EQ curves of Near Wall and Near Corner and the resulting low-frequency responses](images/audio-placement.png)

**Figure 8, left. Placement curves** $`E_{\mathrm{pl}}`$ , without the sum signal and before the peak limit. Free-standing is 0 dB.

**Figure 8, right. End-to-end response below 2 kHz** for a mono input with the other settings at their defaults, normalized at 1 kHz. Below about 50 Hz the measured loudspeakers roll off steeply, and Near Corner is dominated by $`U`$ . The ripple from 60 to 500 Hz is part of the measured loudspeaker and room response and is the same for all placements.

**WH-1000XM6** is a regularized inverse of the headphone response. The response is the mean of the left and right measurements with noise canceling on, normalized to 0 dB at 1 kHz. Gaussian smoothing with a full width at half maximum of 1/3 octave below 4 kHz, widening to 2/3 octave at 7 kHz, gives $`M(f)`$ in dB:

```math
a(f) = 10^{(M(f) - 4)/20}, \qquad
E_{\mathrm{hp}}(f) = 20 \log_{10} \frac{(1+\lambda)\, a}{a^2 + \lambda} \left[ 1 - \sigma\!\left( \frac{f - 5.5\ \mathrm{kHz}}{6\ \mathrm{kHz}} \right) \right], \qquad \lambda = 0.035
```

The inverse is limited to the range from −10 to +4 dB before the fade. The correction ends at 11.5 kHz, because the response above depends strongly on headphone fit. The combined curve becomes a 90 ms minimum-phase FIR through the real cepstrum. Code: [xm6.py](../filters/xm6.py).

![Output EQ, end-to-end response and the change caused by each ear profile](images/audio-eq-and-output.png)

**Figure 9, left. Output EQ.** EQ1 is Near Wall without headphone correction, and EQ4 adds the WH-1000XM6 correction. The peak limit lowers EQ1 by 2.6 dB, which sets its high-frequency level. EQ4 peaks at 3.7 dB and is not lowered.

**Figure 9, right. End-to-end magnitude response** for a mono input with the default settings. The level is the power average of both ears in 1/6-octave bands:

```math
L(f_c) = 10 \log_{10} \left\langle \tfrac{1}{2} \left( |H_L|^2 + |H_R|^2 \right) \right\rangle_{\mathcal{B}(f_c)}
```

It is a digital transfer function (0 dB is unity gain), not a sound pressure level. The lower panel shows the change from Measured. Below 2 kHz it is less than 0.02 dB.

The ±30° pair contributes its own correction, and the modeled room response is not corrected. Together with the averaging across ears, this makes the end-to-end change smaller than in Figure 4. The notch of 6 kHz Dip is −4.1 dB at 5.9 kHz, and the peak of 6 kHz Lift is +4.7 dB at 7.4 kHz.

## Loudness matching and peak control

The stage after the EQ is signal-dependent and not included in the figures. [Level.hpp](../engine/Level.hpp) measures A-weighted energy, summed over both channels, at the input and output. It averages each with a time constant of 3 s:

```math
\overline{E}[m] = e^{-\Delta t / 3\,\mathrm{s}}\, \overline{E}[m-1] + \left( 1 - e^{-\Delta t / 3\,\mathrm{s}} \right) E[m], \qquad
G = \sqrt{\overline{E}_{\mathrm{in}} / \overline{E}_{\mathrm{out}}}
```

$`\Delta t`$ is the block duration. $`G`$ is limited to ±12 dB, smoothed with a 0.65 s time constant and applied equally to both ears. The averages are held during very quiet blocks and crossfades, and $`G`$ is updated after 0.35 s of signal. The A-weighting filters are within 0.15 dB of the analog curve.

**Expected gain.** So that a change of settings does not wait for the average, the engine applies a gain determined in advance with pink noise:

```math
G_{\mathrm{exp}}(\rho) = \left[ 10^{-g_0/10} + \left( 10^{-g_2/10} - 10^{-g_0/10} \right) \frac{\rho^2}{4} \right]^{-1/2}
```

$`g_0`$ and $`g_2`$ are the matching gains in dB at Room Reflections 0 % and 100 %:

| Headphones | Wall Surface | Free-standing | Near Wall | Near Corner |
|---|---|---|---|---|
| Other | Hard | −2.77 / −6.47 | −0.17 / −3.87 | +1.20 / −2.51 |
| Other | Soft | −2.64 / −4.96 | −0.04 / −2.36 | +1.33 / −1.00 |
| WH-1000XM6 | Hard | +0.72 / −3.45 | +0.68 / −3.50 | +2.67 / −1.53 |
| WH-1000XM6 | Soft | +0.88 / −1.88 | +0.84 / −1.95 | +2.83 / +0.02 |

Changes of $`G_{\mathrm{exp}}`$ are applied with a 25 ms time constant. Ear Profile and Center Speaker are not part of the table. The running average corrects for them.

**Peak control.** The gain is lowered within the block when the sample peak would exceed 0.965 of full scale (−0.3 dBFS). It recovers at 0.3 dB/s. This is a sample-peak limit, without true-peak oversampling. A final clamp at ±1 protects the output, and non-finite input samples are replaced by zero. The app adds no further preamplifier gain.

Switching Spatial Mapping, Speaker Placement, Wall Surface, Ear Profile or Headphones crossfades linearly over 80 ms. With Spatial Mapping off, the output samples equal the input after the fade.

## Reproducing the figures

Run `make prepare` once to build the filter banks, then:

```bash
uv run --no-project --python 3.11 --with matplotlib --with numpy --with fonttools python docs/plot_audio_processing.py
uv run --no-project --python 3.11 --with matplotlib --with numpy --with fonttools --with scipy --with h5py python docs/plot_audio_corrections.py
```

The first script draws Figures 3, 4 and 9, and the second draws the others. Both use Futura Condensed Medium, which is part of macOS, and print the values quoted here.

`make -j4 check` verifies the filters and the engine. [check_ears.py](../tests/check_ears.py) compares the correction banks at all six sample rates with the design. [check_ears.cpp](../tests/check_ears.cpp) and [check_ir.cpp](../tests/check_ir.cpp) compare the engine's impulse response with the linear model, with a maximum sample error below 2 × 10⁻⁶.

## References

- H. Wierstorf, *Binaural room impulse responses of a 5.0 surround setup for different listening positions*, 2016. [doi:10.5281/zenodo.160761](https://doi.org/10.5281/zenodo.160761)
- V. R. Algazi, R. O. Duda, D. M. Thompson and C. Avendano, [The CIPIC HRTF Database](https://escholarship.org/uc/item/3d10j9jw), WASPAA 2001
- Kuulokenurkka, [Sony WH-1000XM6 measurements](https://kuulokenurkka.com/en/review-sony-wh-1000xm6/)

License terms are in [ATTRIBUTION.md](../ATTRIBUTION.md).
