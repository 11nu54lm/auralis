"""The mixer against independent double precision convolutions, across its fades."""
import subprocess
import numpy as np
from scipy.signal import fftconvolve

def bank(name):
    return np.fromfile(f'build/{name}-44100.fir','<f4',offset=16).reshape(2,2,-1).astype(float)

def render(x,h):
    return np.stack([sum(fftconvolve(x[:,s],h[s,e])[:len(x)] for s in range(2)) for e in range(2)],axis=1)

LIST=[(1,2,1,1),(1,2,1,1),(1,1,1,1),(1,1,0,1),(1,1,0,0),(1,0,1,0),(1,2,0,1),(0,2,0,1)] # first: state before the start
n=120*512
total=n*(len(LIST)-1)
x=np.random.default_rng(45).normal(0,.02,(total,2)).astype('<f4')
actual=np.frombuffer(subprocess.check_output(['build/check_profiles'],input=x.tobytes()),'<f4').reshape(-1,2)
trim=float(np.fromfile('build/PairHard-44100.fir','<f4',offset=12,count=1)[0])
speakers=[render(x.astype(float),bank('Pair'+s)) for s in ('Hard','Soft')]
low=render(x.astype(float),bank('Sub'))
# Every setting fades linearly over 80 ms. Walls and sub do so before the equalizer.
ramp=np.minimum(1,(np.arange(n)+1)/3528)[:,None]
def weight(value):
    return np.concatenate([(1-ramp)*value(a)+ramp*value(b) for a,b in zip(LIST,LIST[1:])])
bus=sum(weight(lambda m:m[2]==s)*speakers[s] for s in range(2))+weight(lambda m:m[1]==2)*low
wet=sum(weight(lambda m:3*m[3]+m[1]==k)*render(bus,bank(f'EQ{k}')) for k in range(6) if any(3*m[3]+m[1]==k for m in LIST))
on=weight(lambda m:m[0]).copy()
on[:n]=ramp # starts off
ref=.5*((1-on)*x+on*trim*wet)
for k in range(len(LIST)-1):
    sl=slice(k*n,k*n+n)
    error=np.linalg.norm(actual[sl]-ref[sl])/np.linalg.norm(ref[sl])
    print(LIST[k],'to',LIST[k+1],'relative residual dB %.1f'%(20*np.log10(error)))
    assert error<1e-5
