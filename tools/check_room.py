"""Check the log of probe.sh room or calibrate. No music samples are accessed."""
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
    if test:
        # The mapping that these modes switch on: Near Corner, Hard, WH-1000XM6.
        def bank(name):
            return np.fromfile(f"build/{name}-{rate}.fir","<f4",offset=16).reshape(2,2,-1)
        trim=np.fromfile(f"build/PairHard-{rate}.fir","<f4",offset=12,count=1)[0]
        tones=[440,660]
        at=lambda h:np.stack([np.fft.rfft(h[s],n=rate,axis=-1)[:,f] for s,f in enumerate(tones)])
        combined=abs((at(bank("PairHard"))+at(bank("Sub")))*at(bank("EQ5")[[0,0]][:,[0,0]]))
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
            expected=10*np.log10((10**(inp/10))@(combined**2)) +20*np.log10(.5*trim)
            assert np.max(abs(out-expected))<.5,(out,expected)
            verified+=1
        if not modes or modes[-1]!=mode:
            modes.append(mode)
    assert modes==[0,1,0],modes
    assert not test or verified>=2
    print(path,"PASS",modes,"mean callback load %.2f%%"%np.mean(loads), "max ms",row["maxIOms"])
for p in sys.argv[1:]:
    check(p)
