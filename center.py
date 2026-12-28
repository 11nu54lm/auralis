"""Center for profile E: play what both channels share from the measured front speaker.

A voice in the middle of a stereo mix is a phantom: both speakers reach each ear at
slightly different times and cancel around 2 kHz. The control room was also measured
with a real speaker straight ahead. The engine moves M=(L+R)/2 from the stereo pair to
that speaker, so the side signal and its interaural cues are untouched.
Center-<rate>.fir holds the two ear responses twice (LL LR RL RR, fed M on both inputs).
"""
import struct
import h5py
import numpy as np
from scipy.signal import butter, sosfiltfilt
import focus
from bass import contour
from extract import convert
from focus import FS, LEAD, VIEW, cues
from tune import balance, write
from turns import KEEP, TURN
from xm6 import OUT, RATES, fir, smoothstep

def measured():
    """[view -40..40][ear][time] of the speaker at 0 degrees."""
    with h5py.File(focus.source()) as f:
        assert np.allclose(f['ListenerView'][VIEW-TURN:VIEW+TURN+1,0],np.arange(VIEW-TURN,VIEW+TURN+1),atol=.01)
        return f['Data.IR'][VIEW-TURN:VIEW+TURN+1,:,1,:].astype(float)

def early(h,us):
    """Shift in time, the measurement has silence at both ends."""
    n=h.shape[-1]
    return np.fft.irfft(np.fft.rfft(h,n)*np.exp(2j*np.pi*np.fft.rfftfreq(n,1/FS)*us*1e-6),n)

def aligned(raw):
    """Advance the speaker to the phantom's high-frequency arrival, so that amounts
    between 0 and 100 % do not cancel. The same shift applies to all angles and ears."""
    pair=focus.measured()
    gate=round(.0085*FS)
    band=butter(4,[3000,12000],'band',fs=FS,output='sos')
    a=sosfiltfilt(band,(pair[:2]+pair[2:])[:,:gate]/2)
    shifts=np.arange(-20,151,2.)
    score=[np.sum(a*sosfiltfilt(band,early(raw[TURN],us)[:,:gate])) for us in shifts]
    best=shifts[int(np.argmax(score))]
    assert 0<=best<=120,best
    print(f'front speaker advanced by {best:.0f} us')
    return early(raw,best)

def matching(ir):
    """Each ear takes half of the difference between the ears, like focus.matching."""
    grid=20*2**(np.arange(961)/96)
    weight=smoothstep((grid-300)/500)*(1-smoothstep((grid-12000)/5000))
    d=np.clip((focus.direct_level(ir[0],grid)-focus.direct_level(ir[1],grid))/2,-3,3)*weight
    return grid,(-d,d)

def build(raw,rate):
    grid,eq=matching(raw[TURN])
    match=np.stack([fir(rate,grid,c) for c in eq])
    warm=fir(rate,*balance(.5))
    pair=lambda h:np.concatenate([h,h],axis=-2)
    write('Center',rate,focus.shape(convert(pair(raw[TURN]),FS,rate),rate,pair(match),warm).astype('<f4'))
    ms=np.arange(KEEP)/FS*1000
    d=convert((raw[:,:,:KEEP]-raw[TURN,:,:KEEP])*(1-smoothstep((ms-35)/10)),FS,rate)
    d=focus.shape(d,rate,match[None],warm,contour)
    taps=round(.06*rate)
    d=pair(d[:,:,:taps]*(1-smoothstep((np.arange(taps)/rate*1000-50)/10)))
    d[TURN]=0
    with (OUT/f'TurnCenter-{rate}.fir').open('wb') as fp:
        fp.write(struct.pack('<4sIIi',b'TRN2',rate,taps,TURN))
        fp.write(d.astype('<f2').tobytes())

def verify(raw):
    load=lambda name:np.fromfile(OUT/f'{name}-{FS}.fir','<f4',offset=16).reshape(4,-1).astype(float)
    pair=np.pad(load('Focus'),((0,0),(LEAD,0)))
    real=load('Center')
    size=max(pair.shape[1],real.shape[1])
    pair,real=[np.pad(h,((0,0),(0,size-h.shape[1]))) for h in (pair,real)]
    turn=np.fromfile(OUT/f'TurnCenter-{FS}.fir','<f2',offset=16).reshape(2*TURN+1,4,-1)
    worst=0
    for yaw in (-40,-25,-10,-5,5,10,25,40):
        h=real[:2].copy(); h[:,:turn.shape[-1]]+=turn[yaw+TURN,:2]
        worst=max(worst,abs(cues(*h)[0]-cues(*raw[yaw+TURN])[0]))
    print(f'turned center: largest delay difference from measurement {worst:.1f} us')
    assert worst<15
    n=1<<16
    k=np.arange(n//2+1)*FS/n
    bands=np.array([100,200,400,800,1000,1250,1600,2000,2500,3150,4000,6300,8000,12500])
    def spectrum(h):
        P=np.mean(abs(np.fft.rfft(h[:,:round(.0085*FS)],n))**2,axis=0)
        return np.array([10*np.log10(P[(k>=c/2**(1/6))&(k<c*2**(1/6))].mean()) for c in bands])
    def mixed(left,right,amount):
        mid=(left+right)/2*amount
        return (left-mid)*pair[:2]+(right-mid)*pair[2:]+2*mid*real[:2]
    base=spectrum(mixed(1,1,0))
    np.set_printoptions(linewidth=200)
    print('Hz              ',bands)
    for amount in (.25,.5,.75,1):
        c,l=mixed(1,1,amount),mixed(1,0,amount)
        itd,ild=cues(*c)
        side,far=cues(*l)
        print(f'{amount:.0%}: center {itd:+.0f} us, ILD {ild.round(1)}; left only {side:.0f} us, ILD {far.round(1)}')
        change=spectrum(c)-base
        print('center change dB',change.round(1))
        assert abs(itd)<15 and max(abs(ild))<1.5 and change.min()>-3.5 and side>220
    side,far=cues(*mixed(1,0,0)); print(f'0%: left only {side:.0f} us, ILD {far.round(1)}')

if __name__=='__main__':
    raw=aligned(measured())
    for rate in RATES:
        build(raw,rate)
    verify(raw)
