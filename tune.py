"""Subjective voicing of the XM6 profile. The original FIR banks stay unchanged."""
import struct
import numpy as np
from xm6 import OUT, RATES, fir, smoothstep

def write(name,rate,paths,trim=1):
    with (OUT/f'{name}-{rate}.fir').open('wb') as fp:
        fp.write(struct.pack('<4sIIf',b'BRI2',rate,paths.shape[-1],trim))
        fp.write(paths.astype('<f4').tobytes())

def balance(relief=1):
    # relief scales the presence and treble cut. 1 is B, 0 keeps A's upper range.
    f,_,_,base,_=np.loadtxt(OUT/'XM6-response.csv',delimiter=',',skiprows=1).T
    # Broad shelf; avoid boosting very low frequencies below speaker rolloff.
    bass=6.8/(1+(f/178)**3)*smoothstep((f-24)/31)
    presence=-5.8*np.exp(-.5*(np.log2(f/5000)/.61)**2)
    treble=-1.8*smoothstep((f-5500)/2500)*(1-smoothstep((f-12000)/5000))
    warm=np.clip(base+bass+relief*(presence+treble),-9.99,3.99)
    if relief!=1:
        return f,warm
    np.savetxt(OUT/'balance.csv',np.column_stack((f,base,warm,warm-base)),
               delimiter=',',header='Hz,original_dB,balanced_dB,change_dB',comments='',fmt='%.5f')
    for freq in [50,63,80,100,125,160,200,250,500,1000,3000,4000,5000,6300,8000,10000]:
        print(freq,round(np.interp(freq,f,warm-base),2))
    return f,warm

if __name__=='__main__':
    f,warm=balance()
    for rate in RATES:
        h=fir(rate,f,warm)
        z=np.zeros_like(h)
        write('Warm',rate,np.stack([h,z,z,h]))

    # Optional C comparison only. Keep measured direct arrivals untouched, then
    # lift the measured tail with one envelope shared by all four paths.
    from scipy.signal import fftconvolve
    for rate in RATES:
        original=np.fromfile(OUT/f'8030A-{rate}.fir',dtype='<f4',offset=16).reshape(4,-1)
        hp=np.fromfile(OUT/f'Warm-{rate}.fir',dtype='<f4',offset=16).reshape(4,-1)[0]
        t=np.arange(original.shape[-1])/rate
        envelope=10**((4*smoothstep((t-.008)/.005))/20)
        room=original*envelope
        np.testing.assert_array_equal(room[:,t<=.008],original[:,t<=.008])
        combined=fftconvolve(room,hp[None,:],axes=-1)
        write('Space',rate,combined)
