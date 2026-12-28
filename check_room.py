"""Check TapProbe room or calibrate summary. No music samples are accessed."""
from pathlib import Path
import sys
import numpy as np

def check(path):
    lines=Path(path).read_text().splitlines()
    for tail in ["stop=0","removeIO=0","removeDevice=0","removeTap=0","missedStats=0"]:
        assert tail in lines, tail
    assert any(s.startswith("windows=") and s.endswith(" errors=0") for s in lines)
    test=any("source=afplay" in s for s in lines)
    rate=int(float(next(s.split()[1] for s in lines if s.startswith("tap "))))
    frames=int(next(s.split()[0].split("=")[1] for s in lines if s.startswith("frames=")))
    tune="tune" in Path(path).name.lower()
    if test:
        blob=Path(f"build/8030A-{rate}.fir").read_bytes()
        trim=np.frombuffer(blob,"<f4",1,12)[0]
        fir=np.frombuffer(blob,"<f4",offset=16).reshape(2,2,-1)
        response=np.fft.rfft(fir,axis=2)
        tones=[100,5000] if tune else [440,660]
        gains=abs(response[[0,1],:,tones])
        hp=Path(f"build/XM6-{rate}.fir")
        if hp.exists():
            h=np.frombuffer(hp.read_bytes(),"<f4",offset=16).reshape(2,2,-1)
            hp_gain=abs(np.fft.rfft(h[[0,1],[0,1]],n=rate)[:,tones]).T
        if tune:
            warm=np.fromfile(f"build/Warm-{rate}.fir","<f4",offset=16).reshape(2,2,-1)
            warm_gain=abs(np.fft.rfft(warm[[0,1],[0,1]],n=rate)[:,tones]).T
            space=np.fromfile(f"build/Space-{rate}.fir","<f4",offset=16).reshape(2,2,-1)
            space_gain=abs(np.fft.rfft(space,n=2*rate,axis=2)[[0,1],:,np.array(tones)*2])
    modes=[]
    loads=[]
    verified=0
    for i,s in enumerate(lines):
        if not s.startswith("mode="):
            continue
        row=dict(t.split("=") for t in (lines[i-1]+" "+s).split())
        assert all(row[k]=="0" for k in ("invalid","clips","gaps","bad")),row
        assert float(row["maxIOms"])<1000*frames/rate,row
        loads.append(float(row["loadPct"]))
        if not row["silent"].startswith("0/") or row["mode"]=="-1":
            continue
        mode=int(row["mode"])
        inp=np.array(row["rms"].split(","),float)
        out=np.array(row["out"].split(","),float)
        assert np.isfinite(out).all()
        if mode==0:
            assert np.max(abs(out-inp+6.0206))<.02
        elif test:
            combined=space_gain if mode==4 else gains*warm_gain if mode==3 else gains*hp_gain if mode==2 else gains
            expected=10*np.log10((10**(inp/10))@(combined**2)) +20*np.log10(.5*trim)
            assert np.max(abs(out-expected))<.5,(out,expected)
            verified+=1
        if not modes or modes[-1]!=mode:
            modes.append(mode)
    assert modes==([2,3,4,3] if tune else [1,2,1] if "xm6" in Path(path).name.lower() else [0,1,0]),modes
    assert not test or verified>=2
    print(path,"PASS",modes,"mean callback load %.2f%%"%np.mean(loads), "max ms",row["maxIOms"])
for p in sys.argv[1:]:
    check(p)
