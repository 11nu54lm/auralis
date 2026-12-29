"""Only synthesizes a low-level stereo calibration WAV for afplay."""
import math, struct, wave
with wave.open("build/test.wav", "wb") as w:
    w.setparams((2, 2, 44100, 0, "NONE", ""))
    for t in range(45):
        def sample(i, freq, level):
            return int(level * min(1, i/500, (44099-i)/500) *
                       math.sin(2*math.pi*i*freq/44100))
        w.writeframes(b"".join(struct.pack("<hh", sample(i, 440, 650),
            sample(i, 660, 325)) for i in range(44100)))
