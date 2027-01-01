"""Draw the corrections built into the filter banks. Needs the measurements from make prepare."""

from pathlib import Path
import sys

import matplotlib.pyplot as plt
from matplotlib.colors import LinearSegmentedColormap
from matplotlib.ticker import FuncFormatter, MultipleLocator
import numpy as np
from scipy.signal import butter, fftconvolve, sosfiltfilt

from plot_audio_processing import (
    BACKGROUND, COLORS, DIP, EARS, FFT_SIZE, FREQUENCIES, GRID, LEFT, LIFT, NAMES, RATE, RIGHT, ROOT,
    SUBTEXT, TEXT, ZERO, band_power, cosmetics, figure, finish, frequency_axis, legend, magnitude_db,
    mark, mono, padded, read_bank, run)

sys.path.insert(0, str(ROOT))
import center as front_speaker
import ears
import pair
import placement
import room
import surface
from xm6 import smoothstep

LIGHT, DARK = "#9a9a9a", "#1f1f1f"
# Boost and cut, kept apart from the two profile colors.
SIGNED = LinearSegmentedColormap.from_list("signed", ["#5b2a86", "#b79ccb", "#f7f7f7", "#8cc3a0", "#14693c"])
MINUS = "\N{MINUS SIGN}"
DASHED = (0, (4, 2.5))


def signed(value, digits=1):
    return f"{value:+.{digits}f}".replace("-", MINUS)


def note(ax, x, y, text, color=TEXT, **kw):
    ax.annotate(text, (x, y), **{"xytext": (0, 0), "textcoords": "offset points", "fontsize": 12,
                                 "color": color, "va": "center", **kw})


def plot_time_structure(folder, output):
    """Where on the time axis each correction acts."""
    ms = np.linspace(0, 100, 4001)
    rows = [
        ("Ear correction", DIP, (1 - ears_ramp((ms - 8.45) / .65)) * ears_ramp((ms - 2.1) / 1.5),
         "2.1 to 9.1 ms, direct sound only"),
        ("Early-reflection gain", DARK, smoothstep((ms - 8) / 5) * (1 - smoothstep((ms - 50) / 30)),
         "+3 dB from 13 to 50 ms"),
        ("Head-yaw difference", DARK, 1 - smoothstep((ms - 35) / 10), "full to 35 ms, zero after 45 ms"),
        ("Soft absorption", DARK, smoothstep((ms - 8) / 5), "from 8 ms, grows with time"),
        ("Modeled early reflections", LIGHT, np.where(ms < 6.1, 0, 1 - smoothstep((ms - 6.1 - 26) / 10)),
         "excess delay up to 36 ms"),
        ("Modeled reverberation", LIGHT, smoothstep((ms - 16) / 22), "fades in from 16 to 38 ms"),
    ]
    height = 5.9
    fig = figure(height, "Time structure of the corrections",
                 "Gain of each time window, 0 to 1  ·  Time from the start of the impulse response")
    axes = fig.subplots(len(rows), 1, sharex=True)
    fig.subplots_adjust(left=.235, right=RIGHT, bottom=1.16 / height, top=1 - 1.45 / height, hspace=.28)
    for ax, (name, color, envelope, text) in zip(axes, rows):
        cosmetics(ax, "")
        ax.grid(axis="y", visible=False)
        ax.fill_between(ms, envelope, color=color, alpha=.18, lw=0)
        ax.plot(ms, envelope, color=color, lw=2)
        ax.axvline(6.1, color=TEXT, lw=1.2, ls=DASHED)
        ax.set(ylim=(-.04, 1.08), xlim=(0, 100), yticks=[])
        ax.text(-.02, .5, name, transform=ax.transAxes, ha="right", va="center", fontsize=14)
        ax.text(.992, .5, text, transform=ax.transAxes, ha="right", va="center", fontsize=12, color=SUBTEXT,
                bbox=dict(fc=BACKGROUND, ec="none", alpha=.85, pad=2))
        ax.xaxis.set_major_locator(MultipleLocator(10))
    axes[0].annotate("Direct sound, 6.1 ms", (6.1, 1.08), xytext=(6, 4), textcoords="offset points",
                     fontsize=12, color=TEXT, va="bottom")
    axes[-1].set_xlabel("Time (ms)")
    finish(fig, height, output / "audio-time-structure.png",
           "Blue: selected with Ear Profile. Black: measured response. Gray: modeled room.")


def ears_ramp(x):
    return .5 - .5 * np.cos(np.pi * np.clip(x, 0, 1))


def plot_level_matching(folder, output):
    grid = 20 * 2**(np.arange(961) / 96)
    raw = pair.measured()
    straight = front_speaker.aligned(front_speaker.measured())[front_speaker.TURN]
    done, _ = read_bank(folder, "PairHard")
    middle, _ = read_bank(folder, "CenterHard")
    cases = [("Near paths, LL and RR", "LL minus RR", raw[0], raw[3], done[0], done[3]),
             ("Far paths, LR and RL", "LR minus RL", raw[1], raw[2], done[1], done[2]),
             ("Center loudspeaker", "Left minus right ear", straight[0], straight[1], middle[0], middle[1])]
    height = 4.9
    fig = figure(height, "Left/right level matching",
                 "Direct-sound level difference between mirrored paths, 1/3-octave bands  ·  0 dB is symmetric")
    legend(fig, height, [("Before", LIGHT, "-"), ("After", DARK, "-")])
    axes = fig.subplots(1, 3, sharey=True)
    fig.subplots_adjust(left=LEFT, right=RIGHT, bottom=1.16 / height, top=1 - 1.6 / height, wspace=.08)
    for ax, (title, name, a, b, c, d) in zip(axes, cases):
        cosmetics(ax, title, name)
        before = pair.direct_level(a, grid) - pair.direct_level(b, grid)
        after = pair.direct_level(c, grid) - pair.direct_level(d, grid)
        ax.axvspan(800, 12000, color="#000000", alpha=.04, lw=0)
        ax.axhline(0, color=ZERO, lw=1.2)
        ax.plot(grid, before, color=LIGHT, lw=2.4)
        ax.plot(grid, after, color=DARK, lw=2.4)
        inside = (grid > 800) & (grid < 12000)
        at = np.flatnonzero(inside)[np.argmax(abs(before[inside]))]
        mark(ax, grid[at], before[at], before[at] < 0, -22)
        print(f"{title}: before {before[inside].min():+.2f} to {before[inside].max():+.2f} dB, "
              f"after {after[inside].min():+.2f} to {after[inside].max():+.2f} dB (800 Hz to 12 kHz)")
        frequency_axis(ax, [200, 500, 1000, 2000, 5000, 10000], (200, 15000))
    axes[0].set_ylim(-6, 6)
    axes[0].yaxis.set_major_locator(MultipleLocator(2))
    axes[0].set_ylabel("Level difference (dB)")
    finish(fig, height, output / "audio-level-matching.png",
           "Shaded: full correction, 800 Hz to 12 kHz. Each path receives half of the difference.")


def plot_ear_directions(folder, output):
    base, _ = read_bank(folder, "PairSoft")
    delta = read_bank(folder, "EarPair", is_delta=True)
    times = np.arange(delta.shape[-1]) * 1000 / RATE
    direct = base[:, :len(times)] * (1 - ears_ramp((times - 8.45) / .65))
    centers = np.geomspace(1700, 17000, 600)
    power = lambda ir: band_power(np.abs(np.fft.rfft(ir, FFT_SIZE))**2, centers)
    change = 10 * np.log10(power(direct + delta) / power(direct))

    height = 7.1
    fig = figure(height, "Ear correction of the left and right loudspeaker",
                 "Direct sound relative to Measured  ·  1/6-octave power average  ·  Head yaw 0°")
    handles = [plt.Line2D([], [], color=DARK, lw=2.4), plt.Line2D([], [], color=DARK, lw=1.8, ls=DASHED)]
    axes = fig.subplots(2, 2, sharex=True, sharey=True)
    fig.subplots_adjust(left=LEFT, right=RIGHT, bottom=1.16 / height, top=1 - 1.6 / height, wspace=.07, hspace=.3)
    for k in range(2):
        for speaker, ax in enumerate(axes[k]):
            cosmetics(ax, f"{NAMES[k + 1]}  ·  {('Left loudspeaker, 30° left', 'Right loudspeaker, 30° right')[speaker]}")
            ax.axvspan(5000, 7500, color="#000000", alpha=.04, lw=0)
            ax.axhline(0, color=ZERO, lw=1.2)
            near, far = change[k, 2 * speaker + speaker], change[k, 2 * speaker + 1 - speaker]
            ax.plot(centers, far, color=COLORS[k + 1], lw=1.8, ls=DASHED, alpha=.8)
            ax.plot(centers, near, color=COLORS[k + 1], lw=2.4)
            for find in (np.argmin, np.argmax):
                at = find(near)
                mark(ax, centers[at], near[at], near[at] < 0, -24 if centers[at] > 12000 else 0)
            print(f"{NAMES[k + 1]}, {('left', 'right')[speaker]} loudspeaker: near ear {near.min():+.1f} dB at "
                  f"{centers[near.argmin()]:.0f} Hz, {near.max():+.1f} dB at {centers[near.argmax()]:.0f} Hz; "
                  f"at 6 kHz near {np.interp(6000, centers, near):+.1f}, far {np.interp(6000, centers, far):+.1f} dB")
            frequency_axis(ax, [2000, 3000, 4000, 6000, 8000, 12000, 16000], (1700, 17000), label=k == 1)
    fig.legend(handles, ["Near ear", "Far ear"], loc="upper right", bbox_to_anchor=(RIGHT + .008, 1 - .3 / height),
               frameon=False, fontsize=13, ncol=2, handlelength=1.9, columnspacing=1.6, handletextpad=.6)
    axes[0, 0].set_ylim(-11.5, 11.5)
    axes[0, 0].yaxis.set_major_locator(MultipleLocator(4))
    fig.supylabel("Magnitude change (dB)", x=.022, y=.5, fontsize=13, color=SUBTEXT)
    finish(fig, height, output / "audio-ear-loudspeakers.png",
           "Near ear: same side as the loudspeaker. Far ear: opposite side. Labels: extremes at the near ear. Shaded: 5\N{EN DASH}7.5 kHz.")

    table = np.loadtxt(ROOT / "EarCurves.csv", delimiter=",")
    curves = table[:, 1:].T.reshape(2, 25, 2, -1)
    height = 7.3
    fig = figure(height, "Ear correction by direction",
                 "Target curves for every azimuth in the horizontal plane  ·  Positive azimuth is to the right")
    axes = fig.subplots(2, 2, sharex=True, sharey=True)
    fig.subplots_adjust(left=LEFT, right=.895, bottom=1.16 / height, top=1 - 1.6 / height, wspace=.07, hspace=.25)
    for k in range(2):
        for i, ax in enumerate(axes[k]):
            cosmetics(ax, f"{NAMES[k + 1]}  ·  {EARS[i]}")
            ax.grid(False)
            fine = np.linspace(-80, 80, 321)
            dense = np.array([np.interp(fine, ears.AZ, column) for column in curves[k, :, i].T]).T
            image = ax.pcolormesh(table[:, 0], fine, dense, cmap=SIGNED, vmin=-8, vmax=8,
                                  shading="nearest", rasterized=True)
            for angle, name in ((-30, "Left"), (0, "Center"), (30, "Right")):
                ax.axhline(angle, color=DARK, lw=1, ls=DASHED)
                ax.text(2260, angle + 2, name, fontsize=13, va="bottom", color=TEXT)
            frequency_axis(ax, [3000, 4000, 6000, 8000, 12000], (2180, 15300), label=k == 1)
            ax.set_yticks([-80, -60, -30, 0, 30, 60, 80])
            ax.yaxis.set_major_formatter(FuncFormatter(lambda v, _: f"{v:+.0f}°".replace("-", MINUS) if v else "0°"))
    fig.supylabel("Azimuth relative to the head", x=.018, y=.5, fontsize=13, color=SUBTEXT)
    bar = fig.colorbar(image, cax=fig.add_axes([.915, 1.16 / height, .016, 1 - 2.76 / height]))
    bar.set_ticks([-8, -4, 0, 4, 8], labels=[f"{MINUS}8", f"{MINUS}4", "0", "+4", "+8"])
    bar.outline.set_visible(False)
    bar.ax.tick_params(length=0)
    bar.ax.set_title("dB", fontsize=12, color=SUBTEXT, pad=8)
    finish(fig, height, output / "audio-ear-directions.png",
           "Green: boost. Purple: cut. Dashed: loudspeakers at 0° head yaw. Turning the head left by 10° moves all three up by 10°.")


def plot_room(folder, output):
    # Absolute level of the modeled reflections, as in room.design().
    lo, hi = -6., 6.
    for _ in range(18):
        tilt = (lo + hi) / 2
        e = room.energy(room.early(0, tilt))
        if e[0] + e[2] < e[1] + e[3]:
            lo = tilt
        else:
            hi = tilt
    early, tail = room.early(0, tilt), room.late()
    e = room.energy(tail)
    tail = tail * np.sqrt(e.mean() / e)[:, None]
    tail *= np.sqrt(.9 * room.energy(early).sum() / room.energy(tail).sum())
    tail[:, :early.shape[1]] += early
    direct = pair.measured()[:, :round(.0085 * RATE)]
    level = np.sqrt(room.energy(direct).sum() / room.energy(tail).sum() * 10**(-room.RATIO_DB / 10))

    height = 8.2
    fig = figure(height, "Modeled room",
                 "5.2 × 5.25 × 2.5 m  ·  Reflection levels at Room Reflections 50 %, where the bank gain is 0 dB")
    axes = fig.subplots(2, 2)
    fig.subplots_adjust(left=LEFT, right=RIGHT, bottom=1.16 / height, top=1 - 1.6 / height, wspace=.16, hspace=.42)
    (echo, decay), (times, loss) = axes

    cosmetics(echo, "Early reflections, left loudspeaker", "Level re direct (dB)")
    images = sorted(room.images(room.SPEAKERS[0]))
    for first, color, size, name in ((False, LIGHT, 4, "Higher order"), (True, DARK, 7, "First order")):
        chosen = [(d * 1000, 20 * np.log10(g * level) - side * tilt) for d, g, _, order, side, _ in images
                  if (order == 1) == first and g > 1e-4]
        x, y = np.array(chosen).T
        echo.vlines(x, -40, y, color=color, lw=1.1 if not first else 1.8)
        echo.plot(x, y, "o", ms=size, color=color, label=name)
        if first:
            for k, name_, offset, align in ((0, "Floor, ceiling", (4, 14), "center"), (3, "Front, left", (9, 2), "left"),
                                            (4, "Rear", (-8, 4), "right"), (5, "Right", (4, 12), "left")):
                note(echo, *chosen[k], name_, xytext=offset, ha=align)
            print("first-order reflections (ms, dB):", [(round(a, 1), round(b, 1)) for a, b in chosen])
    echo.set(xlim=(-1, 37), ylim=(-40, 4))
    echo.vlines(0, -40, 0, color=LIFT, lw=2.4)
    echo.plot(0, 0, "o", ms=8, color=LIFT)
    note(echo, 0, 0, "Direct sound", xytext=(9, 0))
    echo.set_xlabel("Delay after the direct sound (ms)")
    echo.xaxis.set_major_locator(MultipleLocator(5))
    echo.legend(loc="upper right", frameon=False, fontsize=12, handlelength=1)

    cosmetics(decay, "Energy decay, 200 Hz to 8 kHz", "Level (dB)")
    eq = read_bank(folder, "EQ4")[0][0]
    band = butter(4, (200, 8000), "bandpass", fs=RATE, output="sos")
    for wall, rho, color, style, name in (("Hard", .6, LIGHT, "-", "Hard, 30 %"), ("Soft", .6, DARK, "-", "Soft, 30 %"),
                                          ("Soft", 0, DARK, DASHED, "Soft, 0 %")):
        speakers, front, walls = [mono(read_bank(folder, n + wall)[0]) for n in ("Pair", "Center", "Room")]
        whole = .3 * speakers + .7 * front + rho * padded(walls, speakers.shape[-1])
        whole = sosfiltfilt(band, fftconvolve(whole, eq[None], axes=-1))
        energy = np.sum(whole**2, axis=0)
        curve = 10 * np.log10(np.cumsum(energy[::-1])[::-1] / energy.sum())
        t = np.arange(len(curve)) / RATE * 1000
        decay.plot(t, curve, color=color, lw=2.2 if style == "-" else 1.6, ls=style, label=name)
        print(name, {ms: round(float(np.interp(ms, t, curve)), 1) for ms in (20, 50, 100, 200, 300)})
    decay.set(xlim=(0, 400), ylim=(-62, 3))
    decay.set_xlabel("Time (ms)")
    decay.legend(loc="upper right", frameon=False, fontsize=12, handlelength=1.9, title="Wall, Room Reflections",
                 title_fontsize=12)

    cosmetics(times, "Reverberation time of the model", "RT60 (s)")
    edges = np.array([90, 180, 355, 710, 1400, 2800, 5600, 11000, 18000])
    hard = np.array([.45, .45, .42, .40, .36, .31, .25, .18])
    middle = np.sqrt(edges[:-1] * edges[1:])
    soft = 60 / (60 / hard + surface.loss(middle, 1) * surface.WALLS * 1000 / surface.BOUNCE_MS)
    for values, color, name, above in ((hard, LIGHT, "Hard", True), (soft, DARK, "Soft", False)):
        times.plot(middle, values, "o-", color=color, lw=2.2, ms=6, label=name)
        for x, v in zip(middle, values):
            if not above and x < 400:
                continue
            note(times, x, v, f"{v:.2f}", xytext=(0, 11 if above else -12), ha="center", fontsize=11)
    print("Soft RT60", np.round(soft, 3))
    frequency_axis(times, [125, 250, 500, 1000, 2000, 4000, 8000, 16000], (90, 20000))
    times.set_ylim(0, .55)
    times.legend(loc="lower left", frameon=False, fontsize=12, handlelength=1.6)

    cosmetics(loss, "Additional absorption, Soft", "Attenuation (dB)")
    f = np.geomspace(90, 20000, 400)
    for n, color in ((1, "#b5b5b5"), (2, "#808080"), (4, DARK)):
        loss.plot(f, surface.loss(f, n), color=color, lw=2.2)
        note(loss, 19000, surface.loss(19000, n), f"{n} wall reflection{'s' if n > 1 else ''}", xytext=(0, 10), ha="right")
    loss.plot(1000, surface.loss(1000, 4), "o", ms=7, color=TEXT, mec=BACKGROUND, mew=1.6)
    note(loss, 1000, surface.loss(1000, 4), "Half of the maximum at 1 kHz", xytext=(-10, 4), ha="right")
    frequency_axis(loss, [125, 250, 500, 1000, 2000, 4000, 8000, 16000], (90, 20000))
    loss.set_ylim(0, 9.5)
    finish(fig, height, output / "audio-room.png",
           "Energy decay: backward integration, mono input, default settings, both ears. Reflection levels: broadband gain before the absorption filters.")


def plot_placement(folder, output):
    f = np.geomspace(20, 20000, 1200)
    boundary = 6.8 / (1 + (f / 178)**3) * smoothstep((f - 24) / 31)
    corner = boundary + np.interp(f, placement.headphones()[0], placement.contour(placement.headphones()[0]))
    height = 5.5
    fig = figure(height, "Speaker Placement",
                 "Low-frequency gain of boundaries behind the loudspeakers")
    legend(fig, height, [("Free-standing", LIGHT, DASHED), ("Near Wall", LIGHT, "-"), ("Near Corner", DARK, "-")])
    design, result = fig.subplots(1, 2)
    fig.subplots_adjust(left=LEFT, right=RIGHT, bottom=1.16 / height, top=1 - 1.6 / height, wspace=.14)
    ticks = [20, 50, 100, 200, 500, 1000, 2000]
    cosmetics(design, "EQ curve, before the peak limit")
    design.axhline(0, color=ZERO, lw=1.2)
    design.plot(f, corner, color=DARK, lw=2.4)
    design.plot(f, boundary, color=LIGHT, lw=2.4)
    note(design, 124, np.interp(124, f, corner), "+2.5 dB peaking filter, 124 Hz, Q 0.83", xytext=(14, 12))
    note(design, 178, np.interp(178, f, boundary), "Half gain at 178 Hz", xytext=(-12, -14), ha="right")
    design.plot([124, 178], [np.interp(124, f, corner), np.interp(178, f, boundary)], "o", ms=7, color=TEXT,
                mec=BACKGROUND, mew=1.6, ls="none")

    # The same mono signal through the complete linear path of each placement.
    speakers, front, walls = [mono(read_bank(folder, n + "Soft")[0]) for n in ("Pair", "Center", "Room")]
    low = mono(read_bank(folder, "Sub")[0])
    points = np.array([30., 40, 50, 63, 100, 125, 250, 500, 4000])
    def level(number, centers, settings):
        c, rho = settings
        taps = speakers.shape[-1]
        whole = (1 - c) * speakers + c * front + rho * padded(walls, taps) + (number % 3 == 2) * padded(low, taps)
        spectrum = np.fft.rfft(whole, FFT_SIZE) * np.fft.rfft(read_bank(folder, f"EQ{number}")[0][0], FFT_SIZE)
        return 10 * np.log10(band_power(np.mean(np.abs(spectrum)**2, axis=0), centers))
    cosmetics(result, "End-to-end response", "Level (dB)")
    result.axhline(0, color=ZERO, lw=1.2)
    for number, color, style in ((3, LIGHT, DASHED), (4, LIGHT, "-"), (5, DARK, "-")):
        curve = lambda x, s: level(number, x, s) - level(number, np.array([1000.]), s)
        result.plot(f, curve(f, (.7, .6)), color=color, lw=2.4 if style == "-" else 1.8, ls=style)
        if number == 3:
            continue
        for s in ((.7, .6), (0, 0)):
            change = curve(points, s) - level(3, points, s) + level(3, np.array([1000.]), s)
            print(f"{placement.PLACEMENTS[number % 3]} re Free-standing, center {s[0]} room {s[1]}:",
                  dict(zip(points.tolist(), np.round(change, 1).tolist())))
        print("  absolute:", dict(zip(points.tolist(), np.round(curve(points, (.7, .6)), 1).tolist())))
    for ax in (design, result):
        frequency_axis(ax, ticks, (20, 2000))
    design.set_ylim(-1.5, 10)
    design.yaxis.set_major_locator(MultipleLocator(3))
    result.set_ylim(-32, 14)
    result.yaxis.set_major_locator(MultipleLocator(6))
    design.set_ylabel("Gain (dB)")
    response = np.fft.rfft(read_bank(folder, "Sub")[0][0], FFT_SIZE)
    print("sub peak per input", magnitude_db(response).max())
    finish(fig, height, output / "audio-placement.png",
           "Right: mono input, default settings, 1/6-octave bands, 0 dB at 1 kHz. Near Corner includes the low-frequency sum signal.")


if __name__ == "__main__":
    run(__doc__, plot_time_structure, plot_level_matching, plot_ear_directions, plot_room, plot_placement)
