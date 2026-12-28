"""Build an ANC-on WH-1000XM6 pressure equalizer for post-BRIR use only."""
from pathlib import Path
import hashlib
import struct
import subprocess
import sys

import numpy as np
from scipy.ndimage import gaussian_filter1d

OUT = Path(__file__).resolve().parent / 'build'
RATES = (44100,48000,88200,96000,176400,192000)
SOURCES = {
    'xm6-L.txt': ('https://kuulokenurkka.squig.link/data/WH-1000XM6%20(ANC%20ON)%20**%20L.txt',
                  '403417d2289752d8442d5a49ccd86179bb135b09002f761b83f3c4df0e04db70'),
    'xm6-R.txt': ('https://kuulokenurkka.squig.link/data/WH-1000XM6%20(ANC%20ON)%20**%20R.txt',
                  '2c3dbef25df77ec9f3d9244d0c4ef83ceedeea7432ec3637cbdc45dea7801140'),
    'xm6.csv': ('https://raw.githubusercontent.com/jaakkopasanen/AutoEq/master/measurements/Kuulokenurkka/data/over-ear/Sony%20WH-1000XM6.csv',
                '33bc70f5f2cc4d53423b7480035cca6b4d70abab734f640ece95c4fc52416548')
}

def measures():
    for name,(url,digest) in SOURCES.items():
        path=OUT/name
        if not path.exists() and '--download' in sys.argv:
            subprocess.run(['curl','-fsSL','--retry','2',url,'-o',path],check=True)
        if hashlib.sha256(path.read_bytes()).hexdigest()!=digest:
            raise ValueError(f'{name} changed, verify source before regenerating')
    l,r=[np.loadtxt(OUT/f'xm6-{ear}.txt',delimiter=';',skiprows=1).T for ear in 'LR']
    np.testing.assert_array_equal(l[0],r[0])
    f=l[0]
    avg=(l[1]+r[1])/2
    avg-=np.interp(1000,f,avg)
    cf,db=np.loadtxt(OUT/'xm6.csv',delimiter=',',skiprows=1).T
    diff=np.abs(np.interp(cf,f,avg)-db)
    print('AutoEq crosscheck 95th percentile dB',np.percentile(diff,95))
    if np.percentile(diff,95)>.05:
        raise ValueError('ANC curve mismatch')
    return f,avg

def smoothstep(x):
    x=np.clip(x,0,1)
    return x*x*(3-2*x)

def design():
    freq,raw=measures()
    grid=20*2**(np.arange(961)/96)
    y=np.interp(grid,freq,raw)
    # Gaussian FWHM 1/3 octave below 4 kHz, 2/3 above 7 kHz.
    narrow,broad=[gaussian_filter1d(y,96*w/2.355,mode='nearest') for w in (1/3,2/3)]
    sm=narrow+(broad-narrow)*smoothstep((grid-4000)/3000)
    # Tikhonov magnitude inverse, relative to a +4 dB pressure reference.
    # Retain absolute headroom and avoid chasing fit-dependent high frequency nulls.
    a=10**((sm-4)/20)
    reg=.035
    inv=20*np.log10((1+reg)*a/(a*a+reg))
    confidence=1-smoothstep((grid-5500)/6000)
    eq=np.clip(inv,-10,4)*confidence
    np.savetxt(OUT/'XM6-response.csv',np.column_stack((grid,y,sm,eq,sm+eq)),
               delimiter=',',fmt='%.5f',header='Hz,measured_dB,smoothed_dB,EQ_dB,predicted_dB',comments='')
    return grid,sm,eq

def fir(rate,grid,eq):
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
    print(rate,taps,'max error dB',round(err,4),'range',actual.min(),actual.max())
    if not (err<.05 and actual.max()<4.01 and actual.min()>-10.01):
        raise ValueError('EQ response out of bounds')
    return h

if __name__=='__main__':
    OUT.mkdir(exist_ok=True)
    grid,sm,eq=design()
    for rate in RATES:
        h=fir(rate,grid,eq)
        zero=np.zeros_like(h)
        with (OUT/f'XM6-{rate}.fir').open('wb') as out:
            out.write(struct.pack('<4sIIf',b'BRI2',rate,len(h),1))
            out.write(np.stack([h,zero,zero,h]).astype('<f4').tobytes())
    for hz in [50,100,500,1000,2000,3000,4000,5000,8000,12000]:
        print(hz,*(round(np.interp(hz,grid,v),2) for v in (sm,eq,sm+eq)))
