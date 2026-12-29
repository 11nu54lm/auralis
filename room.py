"""Room Reflections: modeled reflections and reverberation, added to the measured ones.

The measured control room is very dry, which favors in-head localization. This
bank places the wall reflections of a modeled living room, each rendered with the
measured direct sound from its own direction, followed by a diffuse tail that
differs between the ears. TurnRoom holds the reflections' change per head angle.
Soft adds absorber panels to the four walls, with the levels of Hard.
The bank's level is the 50 % setting. Nothing here is a measurement of a real room.
"""
from functools import lru_cache
import h5py
import numpy as np
from scipy.signal import butter, fftconvolve, sosfilt, sosfiltfilt
import pair
from extract import convert
from pair import VIEW
from placement import FS, read, write
from surface import BOUNCE_MS, SURFACES, WALLS as SHARE, loss
from turns import TURN, write_turns
from xm6 import RATES, smoothstep

C=343.
WALLS=dict(x=(-2.35,2.85),y=(-2.5,2.75),z=(-1.2,1.3)) # listener at the origin, unequal sides
REFLECT=dict(x=.80,y=.74,z=.62)
SPEAKERS=((-1.,1.732,0.),(1.,1.732,0.))
START,STOP=round(.0045*FS),round(.0085*FS)            # direct sound within a measurement
SIZE=round(.55*FS)
RATIO_DB=4.                                            # direct over room energy, 200 Hz-8 kHz

@lru_cache
def directions():
    """[degree 0..359, positive left][ear][time] direct sound around the head."""
    azimuth={0:30,2:-30,3:110,4:-110}
    with h5py.File(pair.source()) as f:
        d=f['Data.IR'][:,:,:,:STOP].astype(float)
    t=np.arange(START,STOP)/FS*1000
    gate=smoothstep((t-4.6)/.8)*(1-smoothstep((t-7.4)/1.0))
    out=np.empty((360,2,STOP-START))
    for deg in range(360):
        rel=(deg+180)%360-180
        e=(0 if rel>=0 else 2) if abs(rel)<=60 else (3 if rel>0 else 4)
        view=azimuth[e]+VIEW-rel
        if e==4: view+=360*(view<0)
        assert 0<=view<=180,(rel,e,view)
        out[deg]=d[view,:,e,START:]*gate
    return out

def images(speaker):
    """Delay, gain, azimuth, bounce count and bounces off the four walls of each mirrored source, without the direct one."""
    result=[]
    span=range(-3,4)
    def mirrored(axis,k,n):
        lo,hi=WALLS[axis]
        return n*(hi-lo)+(k if n%2==0 else lo+hi-k)
    for nx in span:
        for ny in span:
            for nz in span:
                order=abs(nx)+abs(ny)+abs(nz)
                if not 0<order<=4: continue
                p=np.array([mirrored(a,v,n) for a,v,n in zip('xyz',speaker,(nx,ny,nz))])
                r=np.linalg.norm(p)
                delay=(r-2)/C
                if delay>.036: continue
                gain=2/r*REFLECT['x']**abs(nx)*REFLECT['y']**abs(ny)*REFLECT['z']**abs(nz)
                gain*=1-smoothstep((delay-.026)/.010)
                # Raised or lowered sources keep their interaural cone and front/back side.
                side=np.degrees(np.arcsin(-p[0]/r))
                azimuth=side if p[1]>=0 else 180-side
                result.append((delay,gain,azimuth,order,np.sign(p[0]),abs(nx)+abs(ny)))
    return result

def early(yaw,tilt=0.,soft=False):
    """[LL LR RL RR][time]. tilt in dB trades left-wall against right-wall reflections."""
    bank=directions()
    out=np.zeros((4,round(.06*FS)))
    n=512
    f=np.fft.rfftfreq(n,1/FS)
    spectra={}
    for s,speaker in enumerate(SPEAKERS):
        for delay,gain,azimuth,order,side,walls in images(speaker):
            wanted=(azimuth-yaw)%360
            a=int(np.floor(wanted)); w=wanted-a
            h=(1-w)*bank[a%360]+w*bank[(a+1)%360]
            at=START+delay*FS
            whole=int(at)
            spectrum=np.fft.rfft(h,n)*(1+(f/7000)**2)**(-.5*order)*np.exp(-2j*np.pi*f/FS*(at-whole))
            if soft: spectrum=spectrum*10**(-loss(f,walls)/20)
            h=np.fft.irfft(spectrum,n)[:,:300]*gain*10**(-side*tilt/20)
            out[2*s:2*s+2,whole:whole+300]+=h[:,:out.shape[1]-whole]
    return out

def late(soft=False):
    """Four diffuse tails. Ears share only low frequencies, as in a real diffuse field."""
    rng=np.random.default_rng(20)
    t=np.arange(SIZE)/FS
    n=2*SIZE
    f=np.fft.rfftfreq(n,1/FS)
    diffuse=np.sqrt(np.mean(abs(np.fft.rfft(directions(),n))**2,axis=(0,1)))
    out=np.zeros((4,SIZE))
    edges=[90,180,355,710,1400,2800,5600,11000,18000]
    decay=[.45,.45,.42,.40,.36,.31,.25,.18]
    for s in range(2):
        noise=rng.normal(size=(2,SIZE))
        for lo,hi,rt in zip(edges,edges[1:],decay):
            x=2*np.pi*np.sqrt(lo*hi)*.17/C
            share=max(0,np.sin(x)/x)                    # coherence between points 17 cm apart
            a,b=np.sqrt((1+share)/2),np.sqrt((1-share)/2)
            pair=np.stack([a*noise[0]+b*noise[1],a*noise[0]-b*noise[1]])
            band=sosfilt(butter(3,[lo,hi],'band',fs=FS,output='sos'),pair)
            out[2*s:2*s+2]+=band*10**(-3*t/rt-(soft*loss(np.sqrt(lo*hi),1)/20*SHARE*1000/BOUNCE_MS)*t)
    out*=smoothstep((t-.016)/.022)
    return np.fft.irfft(np.fft.rfft(out,n)*diffuse,n)[:,:SIZE]

def energy(h):
    b=sosfiltfilt(butter(4,[200,8000],'band',fs=FS,output='sos'),h)
    return np.sum(b**2,axis=-1)

def design():
    # Equal energy at both ears for a centered source, despite the unequal walls.
    lo,hi=-6.,6.
    for _ in range(18):
        tilt=(lo+hi)/2
        e=energy(early(0,tilt)); ears=(e[0]+e[2],e[1]+e[3])
        if ears[0]<ears[1]: lo=tilt
        else: hi=tilt
    front=early(0,tilt)
    tail=late()
    e=energy(tail)
    even=np.sqrt(e.mean()/e)[:,None]
    even=even*np.sqrt(.9*energy(front).sum()/energy(tail*even).sum())
    whole=tail*even; whole[:,:front.shape[1]]+=front
    raw=pair.measured()[:,:round(.0085*FS)]
    level=np.sqrt(energy(raw).sum()/energy(whole).sum()*10**(-RATIO_DB/10))
    cut=butter(2,130,'highpass',fs=FS,output='sos')
    finish=lambda h:sosfilt(cut,h*level)
    fade=1-smoothstep((np.arange(SIZE)/SIZE-.85)/.15)
    print(f'wall balance {tilt:.2f} dB')
    for surface in SURFACES:
        soft=surface=='Soft'
        front=early(0,tilt,soft)
        whole=late(soft)*even; whole[:,:front.shape[1]]+=front
        turned=np.stack([finish(early(y,tilt,soft)-front) for y in range(-TURN,TURN+1)])
        for rate in RATES:
            write('Room'+surface,rate,convert(finish(whole)*fade,FS,rate))
            write_turns('Room'+surface,turned,rate)

def verify(surface):
    """Energy ratio, ear balance and similarity between the ears for a centered source."""
    # As heard with the default equalizer, Near Corner and WH-1000XM6.
    tone=read('EQ5')[:1]
    dry,room=[fftconvolve(read(n+surface),tone,axes=-1) for n in ('Pair','Room')]
    room=np.pad(room,((0,0),(0,dry.shape[1])))[:,:dry.shape[1]]
    split=round(.0085*FS)
    for amount in (0,50,100):
        h=dry+room*amount/50
        c=np.stack([h[0]+h[2],h[1]+h[3]])
        e=lambda x:energy(x).sum()
        ratio=10*np.log10(e(c[:,:split])/e(c[:,split:]))
        b=sosfiltfilt(butter(4,[500,4000],'band',fs=FS,output='sos'),c)[:,split:round(.3*FS)]
        x=[abs(np.dot(b[0,40:-40],np.roll(b[1],k)[40:-40])) for k in range(-40,41)]
        iacc=max(x)/np.sqrt(np.sum(b[0]**2)*np.sum(b[1]**2))
        ears=10*np.log10(energy(c)[0]/energy(c)[1])
        itd=pair.cues(c[0],c[1])[0]
        print(f'{surface}, room {amount}%: direct/room {ratio:.1f} dB, late similarity between ears {iacc:.2f}, '
              f'ear balance {ears:+.2f} dB, center {itd:+.0f} us')
        # The pair itself measures 0.6 dB here, above 1 kHz.
        assert abs(ears)<.75 and abs(itd)<15

if __name__=='__main__':
    design()
    for s in SURFACES:
        verify(s)
