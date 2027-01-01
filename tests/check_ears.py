"""Exercise the installed profile banks, without any music or audio device."""
import numpy as np
import struct
import ears
from common import BUILD, CURVES, FS, RATES

def check(folder):
    table=np.loadtxt(CURVES,delimiter=',')
    values=table[:,1:].T.reshape(2,25,2,-1)
    # At +30 head yaw the left speaker must use the measured frontal profile.
    probe=ears.shape(values,ears.YAW[:,None]+[-30,-30,30,30])
    np.testing.assert_array_equal(probe[:,70,:2],values[:,12])
    np.testing.assert_array_equal(probe[:,10,2:],values[:,12])
    for name in ('Pair','Center'):
        raw=ears.measured(folder,name)
        expected=ears.correction(name,raw)
        assert np.max(np.abs(expected[0]-expected[1]))>1e-6
        for rate in RATES:
            path=folder/f'Ear{name}-{rate}.fir'
            taps=round(ears.LENGTH*rate)
            with path.open('rb') as fp:
                assert struct.unpack('<4sIII',fp.read(16))==(b'EAR1',rate,taps,40)
                data=np.fromfile(fp,'<f4').reshape(2,81,4,taps)
            assert np.isfinite(data).all()
            assert np.max(abs(data[...,round(.0105*rate):]))<1e-6
            assert np.min(np.linalg.norm(data,axis=-1))>1e-7
            if rate==FS:
                np.testing.assert_allclose(expected,data,rtol=2e-6,atol=2e-7)
            if name=='Center':
                np.testing.assert_array_equal(data[:,:,:2],data[:,:,2:])
        print(name,'profiles 027 and 008, 81 angles, all rates PASS')
if __name__=='__main__':
    check(BUILD)
