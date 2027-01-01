"""Rebuild the audio-processing figures from locally generated 44.1 kHz banks."""

import argparse
from pathlib import Path
import struct
import tempfile

from fontTools.ttLib import TTCollection, TTFont
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib import font_manager
from matplotlib.ticker import FuncFormatter, MultipleLocator, NullLocator
import numpy as np


ROOT = Path(__file__).resolve().parent.parent
RATE = 44100
FFT_SIZE = 65536
FREQUENCIES = np.fft.rfftfreq(FFT_SIZE, 1 / RATE)
NAMES = ("Measured", "6 kHz Dip", "6 kHz Lift")
SUBJECTS = ("KEMAR", "CIPIC 027", "CIPIC 008")
EARS = ("Left ear", "Right ear")
# Color is used for the two corrections only. Everything else is black or gray.
MEASURED, DIP, LIFT = COLORS = ("#1f1f1f", "#2a6fdb", "#d9622b")
PLACEMENT, HEADPHONES = "#9a9a9a", "#1f1f1f"
BACKGROUND = "#ffffff"
TEXT = "#1f1f1f"
SUBTEXT = "#666666"
GRID = "#e6e6e6"
ZERO = "#a8a8a8"
# The player's own typeface, see face() in Menu.h.
FUTURA = Path("/System/Library/Fonts/Supplemental/Futura.ttc")
FACE = "Futura-CondensedMedium"
LEFT, RIGHT = .078, .972


def use_font(path, folder):
    """Matplotlib reads only the first face of a collection, so copy out the one we need."""
    fonts = TTCollection(path).fonts if path.suffix.lower() == ".ttc" else [TTFont(path)]
    font = next((f for f in fonts if f["name"].getDebugName(6) == FACE), None)
    if font is None:
        raise ValueError(f"{FACE} not found in {path}")
    family = "Auralis Figure"
    for record in list(font["name"].names):
        if record.nameID in (1, 4, 16):
            font["name"].setName(family, record.nameID, record.platformID, record.platEncID, record.langID)
    single = Path(folder) / "figure.ttf"
    font.save(single)
    font_manager.fontManager.addfont(str(single))
    return font_manager.FontProperties(fname=single).get_name()


def read_bank(folder, name, is_delta=False):
    with (folder / f"{name}-{RATE}.fir").open("rb") as stream:
        tag, rate, taps, extra = struct.unpack("<4sIII", stream.read(16))
        if rate != RATE or tag != (b"EAR1" if is_delta else b"BRI2"):
            raise ValueError(f"Unexpected {name} header")
        if is_delta:
            if extra != 40:
                raise ValueError(f"Unexpected {name} head-angle range")
            return np.fromfile(stream, "<f4").reshape(2, 81, 4, taps)[:, 40].astype(float)
        trim = struct.unpack("<f", struct.pack("<I", extra))[0]
        return np.fromfile(stream, "<f4").reshape(4, taps).astype(float), trim


def mono(paths):
    """Send the same unit impulse to both input channels."""
    return paths[..., :2, :] + paths[..., 2:, :]


def padded(ir, taps):
    return np.pad(ir, [(0, 0)] * (ir.ndim - 1) + [(0, taps - ir.shape[-1])])


def magnitude_db(spectrum):
    return 20 * np.log10(np.maximum(np.abs(spectrum), 1e-12))


def band_power(power, centers):
    """Average power in 1/6-octave bands centered at the plotted frequencies."""
    low = FREQUENCIES.searchsorted(centers / 2**(1 / 12))
    high = FREQUENCIES.searchsorted(centers * 2**(1 / 12))
    integral = np.pad(np.cumsum(power, axis=-1), [(0, 0)] * (power.ndim - 1) + [(1, 0)])
    return (integral[..., high] - integral[..., low]) / (high - low)


def frequency_axis(ax, ticks, limits, label=True):
    ax.set_xscale("log")
    ax.set_xticks(ticks)
    ax.xaxis.set_major_formatter(FuncFormatter(lambda hz, _: f"{hz / 1000:g}k" if hz >= 1000 else f"{hz:g}"))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.set_xlim(*limits)
    if label:
        ax.set_xlabel("Frequency (Hz)")


def cosmetics(ax, title, note=""):
    ax.set_title(title, loc="left", fontsize=15, color=TEXT, pad=9)
    if note:
        ax.set_title(note, loc="right", fontsize=12, color=SUBTEXT, pad=9)
    for spine in ax.spines.values():
        spine.set_visible(False)
    ax.grid(color=GRID, linewidth=.8)
    ax.set_axisbelow(True)
    ax.tick_params(length=0, pad=7)


def figure(height, title, subtitle):
    """Fixed distances in inches, so every figure has the same header."""
    fig = plt.figure(figsize=(10.5, height), facecolor=BACKGROUND)
    y = lambda inches: 1 - inches / height
    fig.text(LEFT, y(.66), title, fontsize=30, color=TEXT)
    fig.text(LEFT, y(1.0), subtitle, fontsize=13.5, color=SUBTEXT)
    return fig


def legend(fig, height, entries):
    """One key for the whole figure, right-aligned on the title's row."""
    handles = [plt.Line2D([], [], color=c, lw=2.4 if ls == "-" else 1.4, ls=ls) for _, c, ls in entries]
    fig.legend(handles, [name for name, _, _ in entries], loc="upper right",
               bbox_to_anchor=(RIGHT + .008, 1 - .3 / height), frameon=False, fontsize=13,
               ncol=len(entries), handlelength=1.7, columnspacing=1.6, handletextpad=.6)


def finish(fig, height, path, caption):
    fig.text(LEFT, .26 / height, caption, fontsize=11.5, color=SUBTEXT)
    fig.savefig(path, dpi=200)
    plt.close(fig)


def mark(ax, hz, db, below, shift=0):
    """Name one extreme of a curve."""
    ax.plot(hz, db, "o", ms=7, color=TEXT, mec=BACKGROUND, mew=1.6, zorder=5)
    ax.annotate(f"{hz / 1000:.1f} kHz  {db:+.1f} dB".replace("-", "\N{MINUS SIGN}"), (hz, db),
                xytext=(shift, -11 if below else 10), textcoords="offset points",
                ha="center", va="top" if below else "bottom", fontsize=12.5, color=TEXT)


def plot_ear_filters(folder, output):
    center, _ = read_bank(folder, "CenterSoft")
    delta = read_bank(folder, "EarCenter", is_delta=True)[:, :2]
    times = np.arange(delta.shape[-1]) * 1000 / RATE
    # Same falling cosine gate as ears.py; the delta has already been windowed.
    gate = .5 + .5 * np.cos(np.pi * np.clip((times - 8.45) / .65, 0, 1))
    front = center[:2, :len(times)] * gate
    peak = np.max(np.abs(front))

    height = 6.5
    fig = figure(height, "Correction impulse responses",
                 "Additive FIR  ·  Center loudspeaker at 0°  ·  Sample rate 44.1 kHz")
    axes = fig.subplots(2, 2, sharex=True, sharey=True)
    fig.subplots_adjust(left=LEFT, right=RIGHT, bottom=1.16 / height, top=1 - 1.6 / height, wspace=.07, hspace=.34)
    for k in range(2):
        for i, ax in enumerate(axes[k]):
            cosmetics(ax, f"{NAMES[k + 1]}  ·  {EARS[i]}", SUBJECTS[k + 1] if i else "")
            wave = 100 * delta[k, i] / peak
            ax.fill_between(times, wave, color=COLORS[k + 1], alpha=.12, lw=0)
            ax.plot(times, wave, color=COLORS[k + 1], lw=1.7)
            at = np.argmax(np.abs(wave))
            print(f"{NAMES[k + 1]} {EARS[i]}: largest {wave[at]:+.1f} % at {times[at]:.2f} ms")
            ax.xaxis.set_major_locator(MultipleLocator(1))
            ax.yaxis.set_major_locator(MultipleLocator(20))
    axes[0, 0].set(xlim=(4, 9), ylim=(-37, 37))
    for ax in axes[1]:
        ax.set_xlabel("Time (ms)")
    fig.supylabel("Normalized amplitude (%)", x=.022, y=.5, fontsize=13, color=SUBTEXT)
    finish(fig, height, output / "audio-ear-correction-ir.png",
           "Normalized to the peak of the windowed direct sound across both ears.")

    table = np.loadtxt(ROOT / "filters" / "EarCurves.csv", delimiter=",")
    profiles = table[:, 1:].T.reshape(2, 25, 2, -1)
    curves = profiles[:, profiles.shape[1] // 2]
    centers = np.geomspace(1700, 17000, 600)
    original_power = band_power(np.abs(np.fft.rfft(front, FFT_SIZE))**2, centers)
    corrected_power = band_power(np.abs(np.fft.rfft(front + delta, FFT_SIZE))**2, centers)
    realized = 10 * np.log10(np.maximum(corrected_power, 1e-20) / np.maximum(original_power, 1e-20))
    height = 5.3
    fig = figure(height, "Direct-sound magnitude correction",
                 "Relative to Measured  ·  Center loudspeaker at 0°")
    legend(fig, height, [(NAMES[1], DIP, "-"), (NAMES[2], LIFT, "-"), ("Target", SUBTEXT, (0, (4, 2.5)))])
    axes = fig.subplots(1, 2, sharey=True)
    fig.subplots_adjust(left=LEFT, right=RIGHT, bottom=1.16 / height, top=1 - 1.6 / height, wspace=.07)
    near = (centers > 5000) & (centers < 7500)
    for i, ax in enumerate(axes):
        cosmetics(ax, EARS[i])
        ax.axvspan(5000, 7500, color="#000000", alpha=.04, lw=0)
        ax.axhline(0, color=ZERO, lw=1.2)
        for k in range(2):
            target = np.interp(centers, table[:, 0], curves[k, i], left=0, right=0)
            ax.plot(centers, target, color=COLORS[k + 1], lw=1.2, ls=(0, (4, 2.5)), alpha=.75)
            ax.plot(centers, realized[k, i], color=COLORS[k + 1], lw=2.4, solid_capstyle="round")
            for find, name in ((np.argmin, "min"), (np.argmax, "max")):
                at = np.flatnonzero(near)[find(realized[k, i][near])]
                print(f"{NAMES[k + 1]} {EARS[i]}, 5-7.5 kHz {name}: {realized[k, i, at]:+.2f} dB at {centers[at]:.0f} Hz")
            print(f"  at 6 kHz {np.interp(6000, centers, realized[k, i]):+.2f} dB, "
                  f"range {realized[k, i].min():+.2f} to {realized[k, i].max():+.2f} dB")
        at = np.flatnonzero(near)[np.argmin(realized[0, i][near])]
        mark(ax, centers[at], realized[0, i, at], True)
        frequency_axis(ax, [2000, 3000, 4000, 6000, 8000, 12000, 16000], (1700, 17000))
    at = np.flatnonzero(near)[np.argmax(realized[1, 1][near])]
    mark(axes[1], centers[at], realized[1, 1, at], False, -14)
    axes[0].set_ylim(-11.5, 11.5)
    axes[0].yaxis.set_major_locator(MultipleLocator(4))
    axes[0].set_ylabel("Magnitude change (dB)")
    finish(fig, height, output / "audio-ear-frequency-response.png",
           "Solid: realized, 1/6-octave power average. Dashed: target. Shaded: 5\N{EN DASH}7.5 kHz.")
    used = times[np.any(delta != 0, axis=(0, 1))]
    print(f"Center delta support: {used[0]:.2f} to {used[-1]:.2f} ms")
    energy = np.cumsum(np.sum(delta**2, axis=(0, 1)))
    print("99 % of the energy between", times[np.searchsorted(energy, np.array([.005, .995]) * energy[-1])], "ms")


def plot_pipeline(folder, output):
    pair, trim = read_bank(folder, "PairSoft")
    center, _ = read_bank(folder, "CenterSoft")
    room, _ = read_bank(folder, "RoomSoft")
    corrections = [read_bank(folder, name, is_delta=True) for name in ("EarPair", "EarCenter")]
    taps = max(pair.shape[-1], center.shape[-1], room.shape[-1])
    # Defaults from the UI. Room 30% is 0.6 times the generated room bank.
    base = .30 * padded(mono(pair), taps) + .70 * padded(mono(center), taps) + .60 * padded(mono(room), taps)
    difference = .30 * mono(corrections[0]) + .70 * mono(corrections[1])
    eq = [read_bank(folder, f"EQ{number}")[0][0] for number in (1, 4)]
    responses = np.fft.rfft(eq, FFT_SIZE)
    centers = np.geomspace(30, 19000, 500)
    levels = []
    for ir in (base, *(base + change for change in padded(difference, taps))):
        transfer = np.fft.rfft(ir, FFT_SIZE) * responses[1] * trim
        power = band_power(np.mean(np.abs(transfer)**2, axis=0), centers)
        levels.append(10 * np.log10(np.maximum(power, 1e-20)))

    ticks, limits = [50, 100, 200, 500, 1000, 2000, 5000, 10000], (30, 19000)
    height = 6.5
    fig = figure(height, "Output EQ and end-to-end response",
                 "Default settings: Near Wall, Soft, Center Speaker 70 %, Room Reflections 30 %, WH-1000XM6")
    grid = fig.add_gridspec(2, 2, left=LEFT, right=RIGHT, bottom=1.16 / height, top=1 - 1.6 / height,
                            wspace=.16, hspace=.42)
    filters = fig.add_subplot(grid[:, 0])
    whole, change = fig.add_subplot(grid[0, 1]), fig.add_subplot(grid[1, 1])

    cosmetics(filters, "Output EQ", "Magnitude (dB)")
    filters.axhline(0, color=ZERO, lw=1.2)
    for db, color, name in zip(magnitude_db(responses), (PLACEMENT, HEADPHONES),
                               ("Near Wall (EQ1)", "Near Wall + WH-1000XM6 (EQ4)")):
        filters.plot(FREQUENCIES, db, color=color, lw=2.4, label=name)
    frequency_axis(filters, ticks, limits)
    filters.set_ylim(-9, 7)
    filters.yaxis.set_major_locator(MultipleLocator(3))
    filters.legend(loc="upper right", frameon=False, fontsize=12.5, handlelength=1.5)

    cosmetics(whole, "End-to-end response, Measured", "Magnitude (dB)")
    whole.plot(centers, levels[0], color=MEASURED, lw=2)
    frequency_axis(whole, ticks, limits, label=False)
    whole.set_ylim(-42, 12)
    whole.yaxis.set_major_locator(MultipleLocator(10))

    cosmetics(change, "Ear profiles relative to Measured", "Magnitude change (dB)")
    change.axhline(0, color=ZERO, lw=1.2)
    for k in (1, 2):
        change.plot(centers, levels[k] - levels[0], color=COLORS[k], lw=1.9, label=NAMES[k])
        moved = levels[k] - levels[0]
        print(f"{NAMES[k]} complete response: {moved.min():+.2f} dB at {centers[moved.argmin()]:.0f} Hz, "
              f"{moved.max():+.2f} dB at {centers[moved.argmax()]:.0f} Hz; "
              f"largest below 2 kHz {np.abs(moved[centers < 2000]).max():.3f} dB")
    frequency_axis(change, ticks, limits)
    change.set_ylim(-7.5, 7.5)
    change.yaxis.set_major_locator(MultipleLocator(3))
    change.legend(loc="upper left", frameon=False, fontsize=12.5, handlelength=1.5)
    finish(fig, height, output / "audio-eq-and-output.png",
           "Right: mono input, power average of both ears, 1/6-octave bands, before loudness matching.")
    for name, db in zip(("EQ1", "EQ4"), magnitude_db(responses)):
        print(f"{name}: {db.min():.2f} to {db.max():.2f} dB, above 12 kHz {db[FREQUENCIES > 12000].mean():.2f} dB")


def run(description, *plots):
    """Shared command line and typography. Each plot gets the bank and output folders."""
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--banks", type=Path, default=ROOT / "build")
    parser.add_argument("--output", type=Path, default=ROOT / "docs" / "images")
    parser.add_argument("--font", type=Path, default=FUTURA, help=f"font file that contains {FACE}")
    args = parser.parse_args()
    if not args.font.is_file():
        parser.error(f"{args.font} not found. Pass a file that contains {FACE} with --font.")
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        plt.rcParams.update({
            "font.family": use_font(args.font, folder),
            "font.size": 13, "font.weight": 500, "axes.titleweight": 500, "axes.labelweight": 500,
            "text.color": TEXT, "axes.labelcolor": SUBTEXT, "axes.labelsize": 13,
            "axes.facecolor": BACKGROUND, "xtick.color": SUBTEXT, "ytick.color": SUBTEXT, "legend.labelcolor": TEXT,
        })
        for plot in plots:
            plot(args.banks, args.output)


if __name__ == "__main__":
    run(__doc__, plot_ear_filters, plot_pipeline)
