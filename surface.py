"""Wall Surface: Hard leaves reflections as they are, Soft adds absorber panels to the walls.

Each bounce off a panelled wall loses up to 2 dB more, mostly above 1 kHz, like porous
panels that cover part of the wall. The direct sound never changes.
"""
import numpy as np
from xm6 import smoothstep

FS=44100
SURFACES=('Hard','Soft')
LOSS_DB=2.
# Mean time between bounces in the modeled room, 4 V / (S c), and the share of them on the four walls.
SIZE=(5.2,5.25,2.5)
AREA=2*(SIZE[0]*SIZE[1]+SIZE[0]*SIZE[2]+SIZE[1]*SIZE[2])
BOUNCE_MS=4*np.prod(SIZE)/AREA/343*1000
WALLS=2*(SIZE[0]*SIZE[2]+SIZE[1]*SIZE[2])/AREA
MOST=16  # bounces, no further loss after about 180 ms

def loss(f,bounces):
    """Extra loss in dB for this many bounces off panelled walls."""
    f=np.asarray(f,float)
    return LOSS_DB*bounces*f**2/(f**2+1000.**2)

def absorb(h):
    """A measured response in a room with panels. Zero phase filters, crossfaded over time."""
    size=h.shape[-1]
    ms=np.arange(size)/FS*1000
    # The first reflection has touched one wall, later sound proportionally more. A direct
    # sound gate at 8-13 ms, the same as for the reflection lift, keeps the start untouched.
    count=np.clip(1+(ms-13)/BOUNCE_MS*WALLS,1,MOST)*smoothstep((ms-8)/5)
    n=2*size
    f=np.fft.rfftfreq(n,1/FS)
    H=np.fft.rfft(h,n)
    out=np.zeros_like(h)
    for k in range(MOST+1):
        weight=np.clip(1-abs(count-k),0,1)
        part=h if k==0 else np.fft.irfft(H*10**(-loss(f,k)/20),n)[...,:size]
        out+=weight*part
    return out
