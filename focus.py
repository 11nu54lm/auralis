"""E: centered, clearer localization. Starts from D, changes four things.

1. The measured head orientation two degrees off nominal, where both speakers
   reach the two ears with matching time differences.
2. Half of the remaining direct-sound level mismatch between mirrored paths is
   applied to each side, so a center signal stays centered across frequency.
3. Half of B's presence and treble cut.
4. +3 dB on measured early reflections only (8-50 ms).
The raw bank omits LEAD samples of silence, which the player restores as the
fixed part of its interaural delay stage.
"""
from concurrent.futures import ProcessPoolExecutor
from functools import lru_cache
import h5py
import numpy as np
from scipy.signal import butter, fftconvolve, sosfiltfilt
from bass import contour, voice
from extract import convert, fetch
from tune import balance, write
from xm6 import OUT, RATES, fir, smoothstep

FS=44100
VIEW=88    # 90 is nominally straight ahead
LEAD=32    # keep equal to Focus::lead in Calypso.hpp


@lru_cache
def source():
    return fetch('8030A',False) # hashes 250 MB, once per process

def measured():
    with h5py.File(source()) as f:
        assert abs(f['ListenerView'][VIEW,0]-VIEW)<.01
        d=f['Data.IR']
        return np.stack([d[VIEW,ear,spk,:] for spk in (0,2) for ear in (0,1)]).astype(float)

def direct_level(h,grid):
    """Direct sound only, 1/3-octave smoothed level in dB."""
    t=np.arange(len(h))/FS*1000
    gate=smoothstep((t-4.8)/.6)*(1-smoothstep((t-8.2)/1.0))
    n=1<<16
    power=np.cumsum(abs(np.fft.rfft(h*gate,n))**2)
    at=lambda f:np.interp(f,np.arange(len(power))*FS/n,power)
    return 10*np.log10((at(grid*2**(1/6))-at(grid*2**(-1/6)))/grid)

def matching(ir):
    """Four EQ curves, each taking half of its mirrored pair's difference."""
    grid=20*2**(np.arange(961)/96)
    weight=smoothstep((grid-300)/500)*(1-smoothstep((grid-12000)/5000))
    result=[None]*4
    for a,b in ((0,3),(1,2)): # LL/RR near, LR/RL far
        d=np.clip((direct_level(ir[a],grid)-direct_level(ir[b],grid))/2,-3,3)*weight
        result[a],result[b]=-d,d
    return grid,result

def cues(near,far):
    """Interaural delay in us below 1.4 kHz and level differences in dB per band."""
    def band(x,lo,hi):
        return sosfiltfilt(butter(4,[lo,hi],'band',fs=FS,output='sos'),x)[:round(.0085*FS)]
    a,b=band(near,150,1400),band(far,150,1400)
    n=1<<15
    c=np.fft.irfft(np.fft.rfft(b,n)*np.conj(np.fft.rfft(a,n)),n*8)
    lag=(np.argmax(np.roll(c,640)[:1280])-640)/8
    ild=[10*np.log10((band(near,*r)**2).sum()/(band(far,*r)**2).sum())
         for r in ((500,1500),(1500,4000),(4000,8000),(8000,14000))]
    return lag/FS*1e6,np.array(ild)

def report(name,ir):
    l,il=cues(ir[0],ir[1]); r,ir_=cues(ir[3],ir[2])
    c,ic=cues(ir[0]+ir[2],ir[1]+ir[3])
    print(f'{name}: ITD L {l:.0f} R {r:.0f} us, center {c:+.0f} us, '
          f'ILD L-R {np.round(il-ir_,1)} dB, center {np.round(ic,1)} dB')
    return l,r,c,il-ir_,ic

def shape(room,rate,match,warm,low=voice):
    """Everything between the measured paths and the bank."""
    size=room.shape[-1]
    room=fftconvolve(room,match,axes=-1)[...,:size]
    ms=np.arange(size)/rate*1000
    room=room*10**(3*smoothstep((ms-8)/5)*(1-smoothstep((ms-50)/30))/20)
    return fftconvolve(low(room,rate),np.broadcast_to(warm,room.shape[:-1]+warm.shape[-1:]),axes=-1)

def build(rate):
    raw=measured()
    grid,eq=matching(raw)
    match=np.stack([fir(rate,grid,c) for c in eq])
    warm=fir(rate,*balance(.5))
    out=shape(convert(raw,FS,rate),rate,match,warm)
    lost=np.sum(out[:,:LEAD]**2)/np.sum(out**2)
    assert lost<1e-6,lost # measurement noise before the first arrival
    write('Focus',rate,out[:,LEAD:])

def verify():
    old=np.fromfile(OUT/f'Depth-{FS}.fir','<f4',offset=16).reshape(4,-1).astype(float)
    out=np.fromfile(OUT/f'Focus-{FS}.fir','<f4',offset=16).reshape(4,-1).astype(float)
    pad=lambda h:np.pad(h,((0,0),(LEAD,0)))
    report('D',old)
    l,r,c,ild,ic=report('E',pad(out))
    assert abs(l-r)<12 and abs(c)<12 and max(abs(ild))<1.5 and max(abs(ic))<1.2

if __name__=='__main__':
    with ProcessPoolExecutor(3) as pool:
        list(pool.map(build,RATES))
    verify()
