"""Head tracking data for the left and right speaker.

TurnPair<surface>-<rate>.fir holds, for each measured degree, the change of the first
45 ms relative to straight ahead, shaped like PairHard or PairSoft. The late room stays
fixed. Half floats: rounding noise is about 70 dB below the change itself.
"""
import struct
import numpy as np
import h5py
import pair
from extract import convert
from pair import VIEW, cues
from placement import FS, read
from surface import SURFACES
from xm6 import OUT, RATES, smoothstep

TURN=40     # degrees to each side, positive is toward the left speaker
KEEP=round(.09*FS)

def views():
    """[view -40..40][LL LR RL RR][time]"""
    with h5py.File(pair.source()) as f:
        at=np.arange(VIEW-TURN,VIEW+TURN+1)
        assert np.allclose(f['ListenerView'][at,0],at,atol=.01)
        d=f['Data.IR'][VIEW-TURN:VIEW+TURN+1,:,:,:]
    return np.stack([d[:,ear,spk,:] for spk in (0,2) for ear in (0,1)],axis=1).astype(float)

def early(raw):
    """Change against straight ahead, first 45 ms."""
    ms=np.arange(KEEP)/FS*1000
    return (raw[...,:KEEP]-raw[TURN,...,:KEEP])*(1-smoothstep((ms-35)/10))

def write_turns(name,d,rate,front=None):
    """front: the response straight ahead, whose predicted treble follows the head too."""
    d=convert(d,FS,rate)
    if front is not None and rate>=88200:
        ahead=convert(front[...,:KEEP],FS,rate)[...,:d.shape[-1]]
        e=pair.extension(ahead+d,rate)-pair.extension(ahead,rate)
        d[...,:e.shape[-1]]+=e
    taps=round(.06*rate)
    d=d[...,:taps]*(1-smoothstep((np.arange(taps)/rate*1000-50)/10))
    d[TURN]=0
    with (OUT/f'Turn{name}-{rate}.fir').open('wb') as fp:
        fp.write(struct.pack('<4sIIi',b'TRN2',rate,taps,TURN))
        fp.write(d.astype('<f2').tobytes())

def read_turns(name):
    return np.fromfile(OUT/f'Turn{name}-{FS}.fir','<f2',offset=16).reshape(2*TURN+1,4,-1).astype(float)

def verify_extension(rate=96000):
    """Turned speakers keep their predicted treble, too."""
    ahead=read('PairSoft',rate)
    turn=np.fromfile(OUT/f'TurnPairSoft-{rate}.fir','<f2',offset=16).reshape(2*TURN+1,4,-1).astype(float)
    n=round(rate/12.5); f=np.fft.rfftfreq(n,1/rate)
    ms=np.arange(round(.02*rate))/rate*1000
    gate=smoothstep((ms-3.5)/1)*(1-smoothstep((ms-8.2)/1.0))
    for yaw in (-40,-20,20,40):
        P=abs(np.fft.rfft((ahead[:,:len(ms)]+turn[yaw+TURN][:,:len(ms)])*gate,n))**2
        at=lambda lo,hi:10*np.log10(P[:,(f>=lo)&(f<hi)].mean(1))
        step=at(22500,40000)-at(18000,20500)
        print(f'{yaw:+d} degrees at {rate}: 22.5-40 kHz {np.round(step,1).tolist()} dB re 18-20.5 kHz')
        assert np.abs(step).max()<3

def verify(raw):
    """Interaural delays of the turned speakers against the raw measurement at that angle."""
    for s in SURFACES:
        front,turn=read('Pair'+s),read_turns('Pair'+s)
        worst=0
        for yaw in (-40,-25,-10,-5,0,5,10,25,40):
            h=front.copy(); h[:,:turn.shape[-1]]+=turn[yaw+TURN]
            m=raw[yaw+TURN]
            for a,b in ((0,1),(2,3)):
                worst=max(worst,abs(cues(h[a],h[b])[0]-cues(m[a],m[b])[0]))
        print(f'{s}: largest delay difference from measurement {worst:.1f} us')
        assert worst<15

if __name__=='__main__':
    raw=views()
    match=pair.matching(raw[TURN])
    for s in SURFACES:
        d=pair.shape(early(raw),match[None],s)
        front=pair.shape(raw[TURN],match,s)
        for rate in RATES:
            write_turns('Pair'+s,d,rate,front)
    verify(raw)
    verify_extension()
