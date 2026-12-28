"""Generate matched-z A-weighting filters with a short HF correction FIR."""
import numpy as np
from scipy.signal import freqz,zpk2sos,sosfreqz
from pathlib import Path
freqs=[20.598997,20.598997,107.65265,737.86223,12194.217,12194.217]
def analog(f):
    return f**4 / np.prod(np.hypot(f[:,None],freqs),axis=1)
def design(fs):
    sos=zpk2sos(np.ones(4),np.exp(-2*np.pi*np.array(freqs)/fs),1)
    target=np.linspace(1,min(fs*.5,20000),8192)
    mag=abs(sosfreqz(sos,target,fs=fs)[1])
    desired=analog(target)/analog(np.array([1000.]))
    # Fit a real, symmetric 25-tap series. Include the unused band for conditioning.
    w=2*np.pi*np.linspace(0.1,fs*.5,8192)/fs
    correction=np.interp(w,2*np.pi*target/fs,desired/mag)
    c=np.linalg.lstsq(np.cos(w[:,None]*np.arange(13)),correction,rcond=None)[0]
    h=np.r_[c[:0:-1]/2,c[0],c[1:]/2]
    fit=mag*abs(freqz(h,worN=target,fs=fs)[1])
    h/=np.interp(1000,target,fit)
    err=np.max(abs(20*np.log10(fit/np.interp(1000,target,fit)/desired)))
    print(fs,'max dB error',err)
    assert err<.15
    return sos,h
def arr(v): return '{'+','.join(format(x,'.17g') for x in v)+'}'
with Path('AWeights.inc').open('w') as fp:
    for fs in (44100,48000,88200,96000,176400,192000):
        sos,h=design(fs)
        fp.write('{'+str(fs)+',{'+','.join(map(arr,sos))+'},'+arr(h)+'},\n')
