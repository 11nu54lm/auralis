"""Center Speaker: play what both channels share from the measured front speaker.

A voice in the middle of a stereo mix is a phantom: both speakers reach each ear at
slightly different times and cancel around 2 kHz. The control room was also measured
with a real speaker straight ahead. The engine moves M=(L+R)/2 from the stereo pair to
that speaker, so the side signal and its interaural cues are untouched.
Center<surface>-<rate>.fir holds the two ear responses twice (LL LR RL RR, fed M on both inputs).
"""
import h5py
import numpy as np
from scipy.signal import butter, sosfiltfilt
import pair
from extract import convert
from pair import VIEW, cues
from placement import FS, read, write
from surface import SURFACES
from turns import TURN, early, read_turns, write_turns
from xm6 import RATES, fir, smoothstep

def measured():
    """[view -40..40][ear][time] of the speaker at 0 degrees."""
    with h5py.File(pair.source()) as f:
        assert np.allclose(f['ListenerView'][VIEW-TURN:VIEW+TURN+1,0],np.arange(VIEW-TURN,VIEW+TURN+1),atol=.01)
        return f['Data.IR'][VIEW-TURN:VIEW+TURN+1,:,1,:].astype(float)

def shift(h,us):
    """Shift in time, the measurement has silence at both ends."""
    n=h.shape[-1]
    return np.fft.irfft(np.fft.rfft(h,n)*np.exp(2j*np.pi*np.fft.rfftfreq(n,1/FS)*us*1e-6),n)

def aligned(raw):
    """Advance the speaker to the phantom's high-frequency arrival, so that amounts
    between 0 and 100 % do not cancel. The same shift applies to all angles and ears."""
    both=pair.measured()
    gate=round(.0085*FS)
    band=butter(4,[3000,12000],'band',fs=FS,output='sos')
    a=sosfiltfilt(band,(both[:2]+both[2:])[:,:gate]/2)
    shifts=np.arange(-20,151,2.)
    score=[np.sum(a*sosfiltfilt(band,shift(raw[TURN],us)[:,:gate])) for us in shifts]
    best=shifts[int(np.argmax(score))]
    assert 0<=best<=120,best
    print(f'front speaker advanced by {best:.0f} us')
    return shift(raw,best)

def matching(ir):
    """Each ear takes half of the difference between the ears, like pair.matching."""
    grid=20*2**(np.arange(961)/96)
    weight=smoothstep((grid-300)/500)*(1-smoothstep((grid-12000)/5000))
    d=np.clip((pair.direct_level(ir[0],grid)-pair.direct_level(ir[1],grid))/2,-3,3)*weight
    return np.stack([fir(FS,grid,c) for c in (-d,d)])

def build(raw,surface):
    match=matching(raw[TURN])
    twice=lambda h:np.concatenate([h,h],axis=-2)
    front=twice(pair.shape(raw[TURN],match,surface))
    d=twice(pair.shape(early(raw),match[None],surface))
    for rate in RATES:
        write('Center'+surface,rate,pair.extended(convert(front,FS,rate),rate))
        write_turns('Center'+surface,d,rate,front)

def verify(raw,surface):
    both,real=read('Pair'+surface),read('Center'+surface)
    turn=read_turns('Center'+surface)
    worst=0
    for yaw in (-40,-25,-10,-5,5,10,25,40):
        h=real[:2].copy(); h[:,:turn.shape[-1]]+=turn[yaw+TURN,:2]
        worst=max(worst,abs(cues(*h)[0]-cues(*raw[yaw+TURN])[0]))
    print(f'{surface}, turned center: largest delay difference from measurement {worst:.1f} us')
    assert worst<15
    n=1<<16
    k=np.arange(n//2+1)*FS/n
    bands=np.array([100,200,400,800,1000,1250,1600,2000,2500,3150,4000,6300,8000,12500])
    def spectrum(h):
        P=np.mean(abs(np.fft.rfft(h[:,:round(.0085*FS)],n))**2,axis=0)
        return np.array([10*np.log10(P[(k>=c/2**(1/6))&(k<c*2**(1/6))].mean()) for c in bands])
    def mixed(left,right,amount):
        mid=(left+right)/2*amount
        return (left-mid)*both[:2]+(right-mid)*both[2:]+2*mid*real[:2]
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
    for s in SURFACES:
        build(raw,s)
        verify(raw,s)
    pair.verify_extension('CenterHard')
