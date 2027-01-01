"""Validate all four full impulse responses and independent, overlapping stereo inputs."""
from pathlib import Path
import struct
import subprocess
import sys
import numpy as np
from scipy.signal import fftconvolve

def verify(path):
    blob = path.read_bytes()
    magic, rate, taps, trim = struct.unpack_from("<4sIIf", blob)
    assert magic == b"BRI2"
    ir = np.frombuffer(blob, "<f4", offset=16).reshape(2, 2, taps)
    rng = np.random.default_rng(480)
    for b in (128, 512, 1024):
        def run(x):
            return np.frombuffer(subprocess.check_output(
                ["build/render", str(path), str(rate), str(b)], input=x.tobytes()),
                "<f4").reshape(x.shape)
        n = ((2*taps+4*b-1)//b)*b
        x = np.zeros((n,2), "<f4")
        # Impulses straddle partitions. Check silence before and after each response.
        x[b-1,0] = x[b+taps+1,1] = 1
        expected = np.zeros_like(x)
        for s, start in enumerate((b-1, b+taps+1)):
            expected[start:start+taps] = ir[s].T
        actual = run(x)
        err = np.max(np.abs(actual-expected))/np.max(abs(ir))
        assert err < 2e-6, err
        x[:taps+17] = rng.normal(size=(taps+17,2))*.1
        y = run(x)
        ref = np.stack([sum(fftconvolve(x[:,s].astype(float),ir[s,e].astype(float))[:n]
                            for s in range(2)) for e in range(2)],axis=1)
        residual = np.linalg.norm(ref-y)/np.linalg.norm(ref)
        assert residual < 2e-6, residual
        print(path.name, b, "impulse rel peak %.3g, stereo residual %.1f dB"%(err,20*np.log10(residual)))

if __name__ == "__main__":
    for p in sys.argv[1:]:
        verify(Path(p))
