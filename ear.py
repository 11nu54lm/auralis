"""Ear fit and Front cue: short filters for the front speaker's input, profile E.

The outer ear marks a source as "in front" with a peak near 3-4 kHz and a notch, here at
7.1 kHz. The notch sits elsewhere for other ears. D is the measured front direct sound
relative to the average over all directions. Ear fit moves D in frequency (+ is a larger
ear, lower notch), Front cue exaggerates it: new D(f) = (1+cue) * D(f*(1+fit)).
These are listening adjustments, not a measurement of the listener.
Ear-<rate>.fir: b'EAR1', rate, taps, count, then float32 [fit -20..20 % by 1][cue 0..100 % by 10][taps].
"""
from concurrent.futures import ProcessPoolExecutor
import struct
import numpy as np
import center
from focus import FS
from room import directions, START
from turns import TURN
from xm6 import OUT, RATES, smoothstep

FITS=np.arange(-20,21)
CUES=np.arange(0,101,10)
GRID=20*2**(np.arange(961)/96)

def level(responses):
    """Power average, 1/6-octave smoothed, dB."""
    n=1<<15
    power=np.cumsum(np.mean([abs(np.fft.rfft(h,n))**2 for h in responses],axis=0))
    at=lambda f:np.interp(f,np.arange(len(power))*FS/n,power)
    return 10*np.log10((at(GRID*2**(1/12))-at(GRID*2**(-1/12)))/GRID)

def cue():
    raw=center.measured()[TURN]
    t=np.arange(raw.shape[-1])/FS*1000
    gate=smoothstep((t-4.6)/.8)*(1-smoothstep((t-7.4)/1.0))
    bank=directions()
    return level(raw*gate)-level(bank.reshape(-1,bank.shape[-1]))

def curve(d,fit,amount):
    moved=np.interp(np.log(GRID*(1+fit/100)),np.log(GRID),d)
    weight=smoothstep((GRID-1500)/1500)*(1-smoothstep((GRID-12000)/4000))
    c=np.clip((1+amount/100)*moved-d,-9,9)*weight
    # Keep the loudness of a voice: no change in pink-noise power from 300 Hz to 8 kHz.
    band=(GRID>=300)&(GRID<=8000)
    return c-10*np.log10(np.mean(10**(c[band]/10)))

def design(rate,c):
    n=1<<int(np.ceil(np.log2(rate/4)))
    db=np.interp(np.fft.rfftfreq(n,1/rate),GRID,c)
    cep=np.fft.irfft(db*np.log(10)/20)
    cep[1:n//2]*=2;cep[n//2+1:]=0
    taps=round(.004*rate)
    h=np.fft.irfft(np.exp(np.fft.rfft(cep)))[:taps]*(1-smoothstep((np.arange(taps)/taps-.6)/.4))
    f=np.fft.rfftfreq(n,1/rate)
    use=(f>100)&(f<16000)
    return h,max(abs(20*np.log10(abs(np.fft.rfft(h,n)))-db)[use])

def build(job):
    rate,d=job
    bank,worst=[],0
    for fit in FITS:
        for amount in CUES:
            h,err=design(rate,curve(d,fit,amount))
            if fit==0 and amount==0: h[:]=0;h[0]=1
            bank.append(h);worst=max(worst,err)
    assert worst<.6,worst
    with (OUT/f'Ear-{rate}.fir').open('wb') as fp:
        fp.write(struct.pack('<4sIII',b'EAR1',rate,len(h),len(bank)))
        fp.write(np.stack(bank).astype('<f4').tobytes())
    return f'{rate} {len(h)} taps, response error {worst:.2f} dB'

if __name__=='__main__':
    d=cue()
    show=np.array([1000,2000,3150,4000,5000,6000,7100,8000,9000,10000,12500])
    print('Hz             ',show)
    print('front cue      ',np.interp(show,GRID,d).round(1))
    for fit,amount in ((-20,0),(-10,0),(10,0),(20,0),(0,50),(0,100),(20,100)):
        print(f'fit {fit:+d} cue {amount:3d}',np.interp(show,GRID,curve(d,fit,amount)).round(1))
    with ProcessPoolExecutor(3) as pool:
        print(*pool.map(build,[(rate,d) for rate in RATES]),sep='\n')
