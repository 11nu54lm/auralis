import subprocess
import numpy as np
from scipy.signal import fftconvolve

def bank(name):
    return np.fromfile(f'build/{name}-44100.fir','<f4',offset=16).reshape(2,2,-1).astype(float)

def render(x,h):
    return np.stack([sum(fftconvolve(x[:,s],h[s,e])[:len(x)] for s in range(2)) for e in range(2)],axis=1)

n=120*512
x=np.random.default_rng(45).normal(0,.02,(n*8,2)).astype('<f4')
actual=np.frombuffer(subprocess.check_output(['build/check_profiles'],input=x.tobytes()),'<f4').reshape(-1,2)
ir=bank('8030A')
trim=float(np.fromfile('build/8030A-44100.fir','<f4',offset=12,count=1)[0])
t=np.arange(ir.shape[-1])/44100
z=np.clip((t-.008)/.005,0,1)
enhanced=ir*10**(.2*z*z*(3-2*z))
wet=render(x.astype(float),ir)
outputs=[x,wet*trim,render(wet,bank('XM6'))*trim,render(wet,bank('Warm'))*trim,
         render(render(x.astype(float),enhanced),bank('Warm'))*trim,render(x.astype(float),bank('Depth'))*trim,
         render(x.astype(float),np.pad(bank('Focus'),((0,0),(0,0),(32,0))))*trim]
start=0
w=np.minimum(1,(np.arange(n)+1)/3528)[:,None]
for k,end in enumerate([2,3,4,3,5,6,3,0]):
    sl=slice(k*n,k*n+n)
    ref=.5*((1-w)*outputs[start][sl]+w*outputs[end][sl])
    error=np.linalg.norm(actual[sl]-ref)/np.linalg.norm(ref)
    print(start,end,'relative residual dB',20*np.log10(error))
    assert error < 1e-5
    start=end
