"""The left and right speaker, before any equalizer.

1. The measured head orientation two degrees off nominal, where both speakers reach the
   two ears with matching time differences.
2. Half of the remaining direct-sound level mismatch between mirrored paths is applied to
   each side, so a center signal stays centered across frequency.
3. +3 dB on measured early reflections only (8-50 ms).
4. Soft: absorber panels, see surface.py.
5. From 88.2 kHz on, a predicted direct sound above the measurement's 22 kHz limit.
"""
from functools import lru_cache
import h5py
import numpy as np
from scipy.signal import butter, fftconvolve, sosfiltfilt
from extract import convert, fetch
from placement import FS, read, write
from surface import SURFACES, absorb
from xm6 import OUT, RATES, fir, smoothstep

VIEW=88    # 90 is nominally straight ahead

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
    """Four filters, each taking half of its mirrored pair's difference."""
    grid=20*2**(np.arange(961)/96)
    weight=smoothstep((grid-300)/500)*(1-smoothstep((grid-12000)/5000))
    result=[None]*4
    for a,b in ((0,3),(1,2)): # LL/RR near, LR/RL far
        d=np.clip((direct_level(ir[a],grid)-direct_level(ir[b],grid))/2,-3,3)*weight
        result[a],result[b]=-d,d
    return np.stack([fir(FS,grid,c) for c in result])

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

def shape(ir,match,surface):
    """Everything between the measured paths and the bank."""
    size=ir.shape[-1]
    ir=fftconvolve(ir,match,axes=-1)[...,:size]
    ms=np.arange(size)/FS*1000
    ir=ir*10**(3*smoothstep((ms-8)/5)*(1-smoothstep((ms-50)/30))/20)
    return absorb(ir) if surface=='Soft' else ir

def extension(h,rate):
    """What to add so that the direct sound continues above the measured band.

    A prediction, not a measurement: each path keeps its own 18-20.5 kHz level, arrival
    time and phase up to the new limit. Reflections stay as measured."""
    n=round(rate/12.5)
    f=np.fft.rfftfreq(n,1/rate)
    ms=np.arange(round(.0105*rate))/rate*1000
    gate=smoothstep((ms-4.8)/.6)*(1-smoothstep((ms-8.2)/1.0))
    D=np.fft.rfft(h[...,:len(ms)]*gate,n)
    band=lambda lo,hi:np.flatnonzero((f>=lo)&(f<=hi))
    k=band(15000,20500)
    delay=-np.angle(np.sum(D[...,k+1]*np.conj(D[...,k]),axis=-1,keepdims=True))/(2*np.pi*12.5)
    turn=np.exp(-2j*np.pi*f*delay)
    level=np.sqrt(np.mean(abs(D[...,band(18000,20500)])**2,axis=-1,keepdims=True))
    k=band(20000,21000)
    phase=np.sum(D[...,k]*np.conj(turn[...,k]),axis=-1,keepdims=True)
    predicted=level*phase/abs(phase)*turn*(1-smoothstep((f/rate-.44)/.055))
    e=np.fft.irfft(smoothstep((f-20500)/1000)*(predicted-D),n)
    ms=np.arange(n)/rate*1000
    return e*(1-smoothstep((ms-15)/5))

def extended(h,rate):
    if rate<88200: return h
    h=h.copy(); e=extension(h,rate)
    h[...,:e.shape[-1]]+=e
    return h

def verify_extension(name):
    """The bank against its measured band, for the rates that carry more than 22 kHz."""
    for rate in (r for r in RATES if r>=88200):
        h=read(name,rate)
        n=round(rate/12.5); f=np.fft.rfftfreq(n,1/rate)
        ms=np.arange(round(.02*rate))/rate*1000
        # Wide enough for the filter's own ringing around the arrival.
        d=h[:,:len(ms)]*smoothstep((ms-3.5)/1)*(1-smoothstep((ms-8.2)/1.0))
        P=abs(np.fft.rfft(d,n))**2
        at=lambda lo,hi:10*np.log10(P[:,(f>=lo)&(f<hi)].mean(1))
        step=[at(lo,hi)-at(18000,20500) for lo,hi in ((21000,22500),(22500,30000),(30000,.43*rate))]
        plain=read(name)
        g=np.fft.rfftfreq(plain.shape[1],1/FS)
        a,b=abs(np.fft.rfft(plain)),abs(np.fft.rfft(h,round(plain.shape[1]*rate/FS)))[:,:len(g)]
        k=(g>100)&(g<20000)
        change=np.sqrt(np.sum((a-b)[:,k]**2)/np.sum(a[:,k]**2))
        print(f'{name} {rate}: above the measurement {np.round(step,1).tolist()} dB re 18-20.5 kHz, '
              f'below 20 kHz changed by {20*np.log10(change):.0f} dB')
        assert np.abs(step).max()<3 and change<1e-3

def verify():
    hard,soft=[read('Pair'+s) for s in SURFACES]
    direct=round(.008*FS)
    np.testing.assert_allclose(soft[:,:direct],hard[:,:direct],atol=1e-6*abs(hard).max())
    for name,ir in zip(SURFACES,(hard,soft)):
        l,il=cues(ir[0],ir[1]); r,ir_=cues(ir[3],ir[2])
        c,ic=cues(ir[0]+ir[2],ir[1]+ir[3])
        print(f'{name}: ITD L {l:.0f} R {r:.0f} us, center {c:+.0f} us, '
              f'ILD L-R {np.round(il-ir_,1)} dB, center {np.round(ic,1)} dB')
        assert abs(l-r)<12 and abs(c)<12 and max(abs(il-ir_))<1.5 and max(abs(ic))<1.2
    f=np.fft.rfftfreq(hard.shape[1],1/FS)
    for lo,hi in ((125,250),(500,1000),(2000,4000),(8000,12000)):
        k=(f>=lo)&(f<hi)
        e=[np.sum(abs(np.fft.rfft(h*(np.arange(h.shape[1])>=round(.013*FS))))[:,k]**2) for h in (soft,hard)]
        print(f'Soft reflections {lo}-{hi} Hz {10*np.log10(e[0]/e[1]):+.1f} dB')

if __name__=='__main__':
    raw=measured()
    match=matching(raw)
    trim=float(np.fromfile(OUT/f'8030A-{FS}.fir','<f4',offset=12,count=1)[0])
    for s in SURFACES:
        h=shape(raw,match,s)
        for rate in RATES:
            write('Pair'+s,rate,extended(convert(h,FS,rate),rate),trim)
    verify()
    verify_extension('PairHard')
