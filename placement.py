"""Speaker placement and headphone correction, one equalizer for both ears.

A boundary behind a speaker halves the space that low frequencies radiate into, which
raises them by up to 6 dB. Near Wall has one boundary, Near Corner two. The second one
is a modeled low-frequency sum signal (Sub) plus a broad 124 Hz contour. The cancellation
that a real wall causes in the low midrange is not modeled.
EQ<n>-<rate>.fir: n = 3*headphones + placement, headphones 0 none, 1 WH-1000XM6.
"""
import struct
import numpy as np
from scipy.signal import butter, sosfilt, sosfreqz
from xm6 import OUT, RATES, fir, smoothstep

FS=44100
PLACEMENTS=('Free-standing','Near Wall','Near Corner')
CEILING=3.99

def write(name,rate,paths,trim=1):
    with (OUT/f'{name}-{rate}.fir').open('wb') as fp:
        fp.write(struct.pack('<4sIIf',b'BRI2',rate,paths.shape[-1],trim))
        fp.write(paths.astype('<f4').tobytes())

def read(name,rate=FS):
    return np.fromfile(OUT/f'{name}-{rate}.fir','<f4',offset=16).reshape(4,-1).astype(float)

def headphones():
    f,_,_,db,_=np.loadtxt(OUT/'XM6-response.csv',delimiter=',',skiprows=1).T
    return f,db

def contour(f):
    """+2.5 dB around 124 Hz, Q .83."""
    w=2*np.pi*124/FS
    a=10**(2.5/40)
    alpha=np.sin(w)/(2*.83)
    bell=np.array([[1+alpha*a,-2*np.cos(w),1-alpha*a,1+alpha/a,-2*np.cos(w),1-alpha/a]])
    return 20*np.log10(abs(sosfreqz(bell/bell[0][3],f,fs=FS)[1]))

def curve(phones,placement):
    """dB on the measurement grid. The peak stays below CEILING by lowering the whole
    curve, so the shape survives. Level matching restores the loudness."""
    f,db=headphones()
    db=db*phones
    if placement:
        # Little lift below the speaker's own rolloff.
        db=db+6.8/(1+(f/178)**3)*smoothstep((f-24)/31)
    if placement==2:
        db=db+contour(f)
    return f,db-max(0,db.max()-CEILING)

def sub(rate):
    """Sum signal below about 47 Hz. Polarity and delay add up with the measured center response."""
    sos=np.vstack([butter(2,23,'highpass',fs=rate,output='sos'),
                   butter(6,47,fs=rate,output='sos')])
    x=np.zeros(round(.5*rate))
    x[round(268*rate/44100)]=1
    y=-.155*sosfilt(sos,x)/2
    t=np.arange(len(y))/rate
    return np.stack([y*(1-smoothstep((t-.4)/.1))]*4)

if __name__=='__main__':
    for rate in RATES:
        write('Sub',rate,sub(rate))
        for phones in (0,1):
            for placement in range(3):
                h=fir(rate,*curve(phones,placement))
                z=np.zeros_like(h)
                write(f'EQ{3*phones+placement}',rate,np.stack([h,z,z,h]))
