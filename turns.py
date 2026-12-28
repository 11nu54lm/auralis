"""Head tracking data for every convolved profile.

Turn<profile>-<rate>.fir holds, for each measured degree, the change of the first
45 ms relative to straight ahead, shaped like that profile. The late room stays
fixed. XM6 A and B filter the 8030A signal, so they need no bank of their own.
Half floats: rounding noise is about 70 dB below the change itself.
"""
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
import struct
import numpy as np
import h5py
from scipy.signal import fftconvolve
from bass import contour
from extract import convert
import focus
from focus import FS, LEAD, cues
from tune import balance
from xm6 import OUT, RATES, fir, smoothstep

TURN=40     # degrees to each side, positive is toward the left speaker
AHEAD={'8030A':90,'Space':90,'Depth':90,'Focus':focus.VIEW}
KEEP=round(.09*FS)

@lru_cache
def views():
    """[view][LL LR RL RR][time], indexed from view 0."""
    with h5py.File(focus.source()) as f:
        d=f['Data.IR'][:,:,:,:]
        assert np.allclose(f['ListenerView'][:,0],np.arange(181),atol=.01)
    return np.stack([d[:,ear,spk,:] for spk in (0,2) for ear in (0,1)],axis=1).astype(float)

def changes(name,rate):
    ahead=AHEAD[name]
    raw=views()[ahead-TURN:ahead+TURN+1,:,:KEEP]
    ms=np.arange(KEEP)/FS*1000
    d=convert((raw-raw[TURN])*(1-smoothstep((ms-35)/10)),FS,rate)
    ms=np.arange(d.shape[-1])/rate*1000
    lead=0
    if name=='Focus':
        lead=LEAD
        grid,eq=focus.matching(views()[ahead])
        d=focus.shape(d,rate,np.stack([fir(rate,grid,c) for c in eq])[None],
                      fir(rate,*balance(.5)),contour)
    elif name!='8030A':
        warm=np.fromfile(OUT/f'Warm-{rate}.fir','<f4',offset=16).reshape(4,-1)[0].astype(float)
        if name=='Space':
            d=d*10**(4*smoothstep((ms-8)/5)/20)
        else:
            d=contour(d,rate)
        d=fftconvolve(d,warm[None,None,:],axes=-1)
    taps=round((.046 if name=='8030A' else .06)*rate)
    d=d[:,:,lead:lead+taps]
    if name!='8030A':
        d=d*(1-smoothstep((np.arange(taps)/rate*1000-50)/10))
    d[TURN]=0
    return d

def build(rate):
    for name in AHEAD:
        d=changes(name,rate)
        with (OUT/f'Turn{name}-{rate}.fir').open('wb') as fp:
            fp.write(struct.pack('<4sIIi',b'TRN2',rate,d.shape[-1],TURN))
            fp.write(d.astype('<f2').tobytes())

def verify():
    """Interaural delays of the turned profile against the raw measurement at that angle."""
    for name,ahead in AHEAD.items():
        lead=LEAD if name=='Focus' else 0
        front=np.fromfile(OUT/f'{name}-{FS}.fir','<f4',offset=16).reshape(4,-1).astype(float)
        turn=np.fromfile(OUT/f'Turn{name}-{FS}.fir','<f2',offset=16).reshape(2*TURN+1,4,-1)
        worst=0
        for yaw in (-40,-25,-10,-5,0,5,10,25,40):
            h=front.copy(); h[:,:turn.shape[-1]]+=turn[yaw+TURN]
            h=np.pad(h,((0,0),(lead,0)))
            m=views()[ahead+yaw]
            for a,b in ((0,1),(2,3)):
                worst=max(worst,abs(cues(h[a],h[b])[0]-cues(m[a],m[b])[0]))
        print(f'{name}: largest delay difference from measurement {worst:.1f} us')
        assert worst<15

if __name__=='__main__':
    with ProcessPoolExecutor(3) as pool:
        list(pool.map(build,RATES[::-1]))
    verify()
