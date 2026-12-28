"""D: keep the B room, add a modeled low-frequency sum signal plus midbass contour."""
import numpy as np
from scipy.signal import butter, sosfilt, fftconvolve
from xm6 import RATES, OUT
from tune import write

def contour(paths,rate):
    # Midbass weight with a broad peaking section (Q=.83, +2.5 dB).
    w=2*np.pi*124/rate
    a=10**(2.5/40)
    alpha=np.sin(w)/(2*.83)
    bell=[[1+alpha*a,-2*np.cos(w),1-alpha*a,1+alpha/a,-2*np.cos(w),1-alpha/a]]
    bell=np.array(bell)/bell[0][3]
    return sosfilt(bell,paths,axis=-1)

def voice(room,rate):
    """Add the modeled low-frequency sum signal and the midbass contour to four paths."""
    # Supplement only the common signal. Polarity and delay chosen for constructive
    # summation with the measured center response across the 45–65 Hz transition.
    sos=np.vstack([butter(2,23,'highpass',fs=rate,output='sos'),
                   butter(6,47,fs=rate,output='sos')])
    impulse=np.zeros(rate)
    impulse[round(268*rate/44100)]=1
    sub=-.155*sosfilt(sos,impulse)
    return contour(room+sub/2,rate)

def design(rate):
    room=np.fromfile(OUT/f'8030A-{rate}.fir','<f4',offset=16).reshape(4,-1).astype(float)
    warm=np.fromfile(OUT/f'Warm-{rate}.fir','<f4',offset=16).reshape(4,-1)[0].astype(float)
    voiced=voice(room,rate)
    combined=fftconvolve(voiced,warm[None,:],axes=-1)
    write('Depth',rate,combined)
    # Compare equal level mono inputs, averaged over both ears, 1/3-octave bands.
    n=rate*2
    def power(h):
        H=np.fft.rfft(h.reshape(2,2,-1),n).sum(0)
        return np.mean(abs(H)**2,axis=0)
    base=power(room)*abs(np.fft.rfft(warm,n))**2
    new=power(combined)
    rows=[]
    for freq in (20,25,31.5,40,50,63,80,100,125,160,200,250,500,1000,3000,5000):
        s=slice(round(2*freq/2**(1/6)),round(2*freq*2**(1/6))+1)
        b,d=[10*np.log10(np.mean(p[s])) for p in [base,new]]
        rows.append([freq,b,d,d-b])
    assert all(abs(delta)<.06 for hz,_,_,delta in rows if hz>=1000)
    assert all(delta>0 for hz,_,_,delta in rows if hz<=250)
    if rate==44100:
        np.savetxt(OUT/'depth.csv',rows,fmt='%.3f',delimiter=',',header='Hz,B_dB,D_dB,delta_dB',comments='')
        print(np.round(rows,2))
if __name__=='__main__':
    for rate in RATES:
        design(rate)
