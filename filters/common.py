"""Sample rates, files, fades and filter design for all filter generators."""
import math
from pathlib import Path
import struct

import numpy as np
from scipy.signal import firwin, resample_poly

ROOT=Path(__file__).resolve().parent.parent
BUILD=ROOT/'build'
CURVES=Path(__file__).resolve().parent/'EarCurves.csv'
FS=44100                # the measurements, all design happens here
RATES=(44100,48000,88200,96000,176400,192000)
GRID=20*2**(np.arange(961)/96)  # Hz, 96 points per octave

def smoothstep(x):
    x=np.clip(x,0,1)
    return x*x*(3-2*x)

def cosine(x):
    """Raised cosine from 0 to 1."""
    return .5-.5*np.cos(np.pi*np.clip(x,0,1))

def write(name,rate,paths,trim=1):
    """A filter bank: LL LR RL RR, 32-bit float."""
    with (BUILD/f'{name}-{rate}.fir').open('wb') as fp:
        fp.write(struct.pack('<4sIIf',b'BRI2',rate,paths.shape[-1],trim))
        fp.write(paths.astype('<f4').tobytes())

def read(name,rate=FS):
    return np.fromfile(BUILD/f'{name}-{rate}.fir','<f4',offset=16).reshape(4,-1).astype(float)

def read_trim(name,rate=FS):
    return float(np.fromfile(BUILD/f'{name}-{rate}.fir','<f4',offset=12,count=1)[0])

def convert(ir,rate,target):
    """One bandlimited polyphase conversion, identical phase and gain for all paths."""
    if rate==target:
        return ir
    gcd=math.gcd(rate,target)
    up,down=target//gcd,rate//gcd
    # Oversample the prototype relative to scipy's default to narrow the transition.
    scale=max(up,down)
    window=firwin(128*scale+1,1/scale,window=('kaiser',12))
    return resample_poly(ir,up,down,axis=-1,window=window)*(rate/target)

def fir(rate,grid,eq):
    """Minimum-phase filter for a curve in dB."""
    # Real cepstrum: causal minimum-phase spectral factor without linear-phase delay.
    taps=round(rate*.09)
    n=1<<int(np.ceil(np.log2(rate*2)))
    freq=np.fft.rfftfreq(n,1/rate)
    db=np.interp(freq,grid,eq)
    cep=np.fft.irfft(db*np.log(10)/20)
    cep[1:n//2]*=2
    cep[n//2+1:]=0
    h=np.fft.irfft(np.exp(np.fft.rfft(cep)))[:taps].copy()
    h*=1-smoothstep((np.arange(taps)/taps-.75)*4)
    h=h.astype('<f4')
    actual=20*np.log10(abs(np.fft.rfft(h.astype(float),n)))
    err=max(abs(actual-db))
    if not (err<.05 and actual.max()<4.01 and actual.min()>-10.01):
        raise ValueError('EQ response out of bounds')
    return h
