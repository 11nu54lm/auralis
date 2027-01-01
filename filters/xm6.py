"""Build an ANC-on WH-1000XM6 pressure equalizer for post-BRIR use only."""
import hashlib
import subprocess
import sys

import numpy as np
from scipy.ndimage import gaussian_filter1d
from common import BUILD, GRID, smoothstep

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
        path=BUILD/name
        if not path.exists() and '--download' in sys.argv:
            subprocess.run(['curl','-fsSL','--retry','2',url,'-o',path],check=True)
        if hashlib.sha256(path.read_bytes()).hexdigest()!=digest:
            raise ValueError(f'{name} changed, verify source before regenerating')
    l,r=[np.loadtxt(BUILD/f'xm6-{ear}.txt',delimiter=';',skiprows=1).T for ear in 'LR']
    np.testing.assert_array_equal(l[0],r[0])
    f=l[0]
    avg=(l[1]+r[1])/2
    avg-=np.interp(1000,f,avg)
    cf,db=np.loadtxt(BUILD/'xm6.csv',delimiter=',',skiprows=1).T
    diff=np.abs(np.interp(cf,f,avg)-db)
    print('AutoEq crosscheck 95th percentile dB',np.percentile(diff,95))
    if np.percentile(diff,95)>.05:
        raise ValueError('ANC curve mismatch')
    return f,avg

def design():
    freq,raw=measures()
    grid=GRID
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
    np.savetxt(BUILD/'XM6-response.csv',np.column_stack((grid,y,sm,eq,sm+eq)),
               delimiter=',',fmt='%.5f',header='Hz,measured_dB,smoothed_dB,EQ_dB,predicted_dB',comments='')
    return grid,sm,eq

if __name__=='__main__':
    BUILD.mkdir(exist_ok=True)
    grid,sm,eq=design()
    for hz in [50,100,500,1000,2000,3000,4000,5000,8000,12000]:
        print(hz,*(round(np.interp(hz,grid,v),2) for v in (sm,eq,sm+eq)))
