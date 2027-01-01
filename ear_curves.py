"""Reproduce the shipped, compact CIPIC spectral differences. No network access.
Usage: python ear_curves.py directory_containing_003.mat_through_040.mat
Inputs are the selected subjects' hrir_final.mat files renamed NNN.mat.
Copyright (c) 2001 The Regents of the University of California (CIPIC data).
"""
from pathlib import Path
import sys
import numpy as np
from scipy.io import loadmat
from scipy.ndimage import gaussian_filter1d

PEOPLE = (3,8,9,10,11,12,15,17,18,19,20,27,28,33,40)
AZ = np.array([-80,-65,-55,*range(-45,46,5),55,65,80])
GRID = 1000*2**(np.arange(-96,410)/96)

def ramp(x):
    return .5-.5*np.cos(np.pi*np.clip(x,0,1))

def curves(path):
    data=loadmat(path)
    result=[]
    for ear in ('l','r'):
        raw=data['hrir_'+ear]
        assert raw.shape==(25,50,200)
        power=abs(np.fft.rfft(raw,n=512))**2
        reference=np.average(power.mean(axis=1),axis=0,weights=np.cos(np.deg2rad(AZ)))
        freq=np.fft.rfftfreq(512,1/44100)
        db=[10*np.log10(np.interp(GRID,freq,row)/np.interp(GRID,freq,reference))
            for row in power[:,8]] # horizontal, measured at zero elevation
        result.append(gaussian_filter1d(db,96/12/2.355,axis=-1))
    return np.stack(result,axis=1)

if __name__=='__main__':
    folder=Path(sys.argv[1])
    rows={n:curves(folder/f'{n:03d}.mat') for n in PEOPLE}
    average=np.mean(list(rows.values()),axis=0)
    taper=ramp((GRID-2200)/1000)*ramp((15100-GRID)/1800)
    keep=(GRID>=2180)&(GRID<=15300)
    table=[GRID[keep]]
    for n in (27,8):
        d=rows[n]-average
        d-=np.average(d,axis=-1,weights=taper)[...,None]
        table.extend((np.clip(d,-8,8)*taper)[...,keep].reshape(50,-1))
    np.savetxt('EarCurves.csv',np.stack(table).T,delimiter=',',fmt='%.5f',
        header='CIPIC Copyright (c) 2001 The Regents of the University of California. Hz then dB for 027 and 008 in ascending azimuth order L then R')
