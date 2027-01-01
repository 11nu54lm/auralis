"""Short additive direct-path filters. Reuses four 44.1 kHz Auralis banks.
The 1-second measured responses and their head-angle deltas are left intact.
"""
from pathlib import Path
import math
import struct
import numpy as np
from scipy.signal import resample_poly

ROOT=Path(__file__).resolve().parent
FS=44100
RATES=(44100,48000,88200,96000,176400,192000)
AZ=np.array([-80,-65,-55,*range(-45,46,5),55,65,80])
YAW=np.arange(-40,41)
LENGTH=.011

def measured(folder,name):
    # Pair and Center are identical on Hard and Soft up to the first wall processing.
    # Use Hard for the correction only. No room bank is modified.
    with (folder/f'{name}Hard-44100.fir').open('rb') as stream:
        magic,rate,taps,trim=struct.unpack('<4sIIf',stream.read(16))
        if (magic,rate)!=(b'BRI2',FS) or taps<1024 or taps>4*FS:
            raise ValueError(f'Unexpected {name} bank')
        base=np.fromfile(stream,'<f4').reshape(4,taps)[:,:1024]
    with (folder/f'Turn{name}Hard-44100.fir').open('rb') as stream:
        magic,rate,taps,limit=struct.unpack('<4sIII',stream.read(16))
        if (magic,rate,limit)!=(b'TRN2',FS,40) or taps<1024 or taps>FS:
            raise ValueError(f'Unexpected Turn{name} bank')
        turns=np.fromfile(stream,'<f2').reshape(81,4,taps)[:,:,:1024]
    if np.any(turns[40]) or not np.isfinite(base).all() or not np.isfinite(turns).all():
        raise ValueError('Damaged Auralis measurement')
    return base.astype(float)+turns.astype(float)

def shape(table,angles):
    # CIPIC uses positive right. Auralis yaw is positive when looking left.
    # angles[view,path] is the speaker direction relative to the head.
    hi=AZ.searchsorted(angles)
    w=((angles-AZ[hi-1])/(AZ[hi]-AZ[hi-1]))[...,None]
    ear=np.arange(4)%2
    return (1-w)*table[:,hi-1,ear,:]+w*table[:,hi,ear,:]

def correction(name,raw):
    table=np.loadtxt(ROOT/'EarCurves.csv',delimiter=',')
    freq=table[:,0]
    values=table[:,1:].T.reshape(2,25,2,-1)
    if not np.all(np.diff(freq)>0) or not np.isfinite(table).all() or abs(values).max()>8:
        raise ValueError('Invalid ear curves')
    n=2048
    bins=np.fft.rfftfreq(n,1/FS)
    curves=np.array([np.interp(bins,freq,v,left=0,right=0) for v in values.reshape(100,-1)])
    offset=[-30,-30,30,30] if name=='Pair' else [0]*4
    db=shape(curves.reshape(2,25,2,-1),YAW[:,None]+offset)
    # Cosine gate relative to 2 m flight time. Keep the correction clear of
    # the modeled room and the late field.
    ms=np.arange(raw.shape[-1])/FS*1000-6.1
    ramp=lambda x:.5-.5*np.cos(np.pi*np.clip(x,0,1))
    gate=1-ramp((ms-2.35)/.65)
    direct=np.fft.rfft(raw*gate,n,axis=-1)
    delta=np.fft.irfft(direct*(10**(db/20)-1),n,axis=-1)[...,:len(ms)]
    delta*=gate*ramp((ms+4)/1.5)
    return delta[...,:round(FS*LENGTH)]

def write(folder,name,delta,rate):
    taps=round(rate*LENGTH)
    g=math.gcd(FS,rate)
    data=delta if rate==FS else resample_poly(delta,rate//g,FS//g,axis=-1,window=('kaiser',10))*FS/rate
    # Rounding the 11 ms endpoint can differ by one zero sample.
    data=np.pad(data,[(0,0)]*3+[(0,1)])[...,:taps]
    if data.shape!=(2,81,4,taps) or not np.isfinite(data).all():
        raise ValueError('Invalid direct-path correction')
    path=folder/f'Ear{name}-{rate}.fir'
    with path.with_suffix('.tmp').open('wb') as fp:
        fp.write(struct.pack('<4sIII',b'EAR1',rate,taps,40))
        fp.write(data.astype('<f4').tobytes())
    path.with_suffix('.tmp').replace(path)

def generate(folder):
    for name in ('Pair','Center'):
        delta=correction(name,measured(folder,name))
        for rate in RATES:
            write(folder,name,delta,rate)
        print(f'Generated Ear{name} for {len(RATES)} sample rates')

if __name__=='__main__':
    generate(ROOT/'build')
