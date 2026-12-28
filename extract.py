"""TU Berlin Calypso central BRIR, Hagen Wierstorf, Zenodo 160761.
Keep all samples. Never normalize, time-align or window individual paths.
"""
import hashlib
import json
import math
from pathlib import Path
import struct
import subprocess
import sys

import h5py
import numpy as np
from scipy.signal import resample_poly

FILES = {
    "8030A": ("6_KEMAR_Calypso_Surround_X+0.0m_Y+0.0m.sofa",
              "d3dcbc94e41db05c1d5f93534ce56aac"),
    "8250A": ("KEMAR_Calypso_Surround_Large_X+0.0m_Y+0.0m.sofa",
              "ac2bb558b0a84600f2ea58268d86938e"),
}
ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
RATES = (44100, 48000, 88200, 96000, 176400, 192000)


def require(ok, message):
    if not ok:
        raise ValueError(message)


def fetch(model, download):
    key, expected = FILES[model]
    path = BUILD / (model + ".sofa")
    if not path.exists() and download:
        url = "https://zenodo.org/records/160761/files/" + key + "?download=1"
        partial = path.with_suffix(".part")
        subprocess.run(["curl", "-fL", "--retry", "3", "-o", partial, url], check=True)
        path = partial
    with path.open("rb") as fp:
        digest = hashlib.file_digest(fp, "md5").hexdigest()
    require(digest == expected, f"{path} checksum mismatch or incomplete download")
    if path.suffix == ".part":
        path = path.rename(path.with_suffix(".sofa"))
    return path


def extract(model, path):
    with h5py.File(path) as f:
        d = f["Data.IR"]
        dims = [axis[0].name[1:] for axis in d.dims]
        require(dims == ["M","R","E","N"], dims)
        variables = {}
        for k, v in f.items():
            if k == "Data.IR" or len(k)==1:
                continue
            variables[k] = dict(shape=list(v.shape), values=v[:].squeeze().tolist(),
                                **{a:v.attrs[a].decode() for a in ("Type","Units") if a in v.attrs})
        meta = dict(file=FILES[model][0], md5=FILES[model][1],
                    source="https://doi.org/10.5281/zenodo.160761", model=model,
                    attributes={k:v.decode() for k,v in f.attrs.items() if isinstance(v,bytes)},
                    dimensions=dims, shape=list(d.shape), variables=variables)
        require(f.attrs["SOFAConventions"] == b"MultiSpeakerBRIR", "convention")
        require(f["ListenerView"].attrs["Type"] == b"spherical", "view")
        for k in ("ListenerPosition","ReceiverPosition","EmitterPosition","SourcePosition"):
            require(f[k].attrs["Type"] == b"cartesian", k)
        pos = f["EmitterPosition"][:,:,0] + f["SourcePosition"][0] - f["ListenerPosition"][0]
        azimuth = np.degrees(np.arctan2(pos[:,1],pos[:,0]))
        view = f["ListenerView"][:]
        front = np.flatnonzero(np.isclose(view[:,0],90) & np.isclose(view[:,1],0)).item()
        relative = (azimuth - view[front,0] + 180)%360-180
        emitters = [int(np.argmin(abs(relative-target))) for target in (30,-30)]
        if model=="8250A": emitters=[0,2]  # diagnostic indices only
        else: require(np.allclose(relative[emitters],[30,-30],atol=2), relative)
        rate = int(f["Data.SamplingRate"][0])
        require(rate==44100 and np.all(f["Data.Delay"][:]==0), "rate or additional delay")
        # For the two front loudspeakers, match the near ear using direct arrivals.
        raw = np.stack([d[front,:,e,:] for e in emitters])
        peak = np.argmax(abs(raw),axis=-1)
        receiver = f["ReceiverPosition"][:,:,0]
        ears = np.argmin(peak,axis=1).tolist()
        if model=="8250A":
            # Large v1 exhibits duplicated channels and inconsistent lateralization.
            # Keep the unmodified arrays for diagnostics only. Never ship a bank.
            center = d[front,:,:,:]
            meta.update(front=front,relativeAzimuth=relative.tolist(),
                        peakByReceiverEmitter=abs(center).argmax(axis=-1).tolist(),
                        duplicatePairs=[[i,j] for i in range(5) for j in range(i+1,5)
                            if np.array_equal(center[:,i],center[:,j])],
                        status="excluded from playback pending channel verification")
            print(model, relative, receiver,meta["peakByReceiverEmitter"],meta["duplicatePairs"])
            np.savez(BUILD/"8250A-unverified.npz", E0=raw[0],E2=raw[1], rate=rate)
            (BUILD/"8250A.json").write_text(json.dumps(meta,indent=2)+"\n")
            return None
        require(sorted(ears)==[0,1], peak)
        require(receiver[ears[0],1]*receiver[ears[1],1]<0, receiver)
        ir = raw[:,ears,:].reshape(4,-1)
        require(np.isfinite(ir).all(), "nonfinite")
        info = {}
        for i,name in enumerate(("LL","LR","RL","RR")):
            h=ir[i]
            info[name]=dict(M=front,R=ears[i%2],E=emitters[i//2],
                            peakIndex=int(abs(h).argmax()),peak=float(abs(h).max()),
                            onsetIndex=int(np.flatnonzero(abs(h)>.1*abs(h).max())[0]))
        for a,b in (("LL","LR"),("RR","RL")):
            require(info[a]["onsetIndex"] < info[b]["onsetIndex"],info)
        meta.update(front=front,relativeAzimuth=relative.tolist(),paths=info)
        print(model, rate, d.shape, relative, receiver, info)
        return ir,rate,meta


def convert(ir, rate, target):
    if rate == target:
        return ir
    gcd = math.gcd(rate,target)
    # One bandlimited polyphase conversion, identical phase and gain for all four paths.
    # Oversample the prototype relative to scipy's default to narrow the transition.
    from scipy.signal import firwin
    up,down=target//gcd,rate//gcd
    scale=max(up,down)
    window=firwin(128*scale+1,1/scale,window=("kaiser",12))
    return resample_poly(ir,up,down,axis=-1,window=window)*(rate/target)


def write_bank(model,ir,rate,meta):
    # Common trim estimated from mean binaural energy for uncorrelated pink inputs.
    # This scalar is used during playback only and never applied to the FIR files.
    freq = np.fft.rfftfreq(ir.shape[1],1/rate)
    band=(freq>=80)&(freq<=15000)
    power = (abs(np.fft.rfft(ir))**2).sum(axis=0)/2
    trim = 1/math.sqrt(np.average(power[band],weights=1/freq[band]))
    print("common trim",trim,"dB",20*np.log10(trim))
    meta.update(playbackTrim=trim, rates=list(RATES))
    np.savez(BUILD/f"{model}.npz", **dict(zip(("LL","LR","RL","RR"),ir)),rate=rate)
    for target in RATES:
        h=convert(ir,rate,target).astype("<f4")
        with (BUILD/f"{model}-{target}.fir").open("wb") as fp:
            fp.write(struct.pack("<4sIIf",b"BRI2",target,h.shape[-1],trim))
            fp.write(h.tobytes())
    (BUILD/f"{model}.json").write_text(json.dumps(meta,indent=2)+"\n")


if __name__=="__main__":
    BUILD.mkdir(exist_ok=True)
    for model in FILES:
        result=extract(model,fetch(model,"--download" in sys.argv))
        if result is not None:
            write_bank(model,*result)
