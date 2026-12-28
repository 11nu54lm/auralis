"""Check a TapProbe calibration log without accessing audio."""
import math
import sys
from pathlib import Path

lines = Path(sys.argv[1]).read_text().splitlines()
for key in ('stop', 'removeIO', 'removeDevice', 'removeTap'):
    assert key+'=0' in lines, key
assert any(line.startswith('windows=') and line.endswith(' errors=0') for line in lines)
seen = set()
for line in lines:
    if not line.startswith('t='):
        continue
    row = dict(field.split('=') for field in line.split())
    assert row['gaps'] == row['bad'] == '0', line
    if float(row['t']) < 2:
        continue
    assert row['silent'].startswith('0/'), line
    gain = float(row['gain'])
    seen.add(gain)
    for channel, amp in enumerate((650, 325)):
        def value(key):
            return float(row[key].split(',')[channel])
        expected = 20 * math.log10(amp/32768)
        assert abs(value('peak')-expected) < .1, line
        assert abs(value('rms')-(expected-3.01)) < .2, line
        if gain:
            assert abs(value('out')-value('rms')-20*math.log10(gain)) < .02, line
        else:
            assert value('out') == -math.inf, line
assert seen == {0, .5, .25}
print('PASS calibration')
