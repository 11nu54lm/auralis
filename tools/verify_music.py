"""Check the log of probe.sh music: numeric summaries only, never audio. Run with python3, without -O."""
from pathlib import Path
import math
import sys

for path in sys.argv[1:]:
    lines = Path(path).read_text().splitlines()
    assert any(line.startswith("source=Music running=1 observe=0") for line in lines)
    for key in ("stop", "removeIO", "removeDevice", "removeTap"):
        assert key+"=0" in lines, key
    assert any(line.startswith("windows=") and line.endswith(" errors=0") for line in lines)
    gains = set()
    windows = silent = gaps = 0
    for line in lines:
        if not line.startswith("t="):
            continue
        row = dict(field.split("=") for field in line.split())
        assert row["bad"] == "0", line
        gaps += int(row["gaps"])
        gain = float(row["gain"])
        windows += 1
        if row["rms"] == "-inf,-inf":
            silent += 1
        elif float(row["diff"]) > -100:
            gains.add(gain)
        for x,y in zip(row["rms"].split(","),row["out"].split(",")):
            if gain == 0 or float(x) == -math.inf:
                assert float(y) == -math.inf, line
            else:
                assert abs(float(y)-float(x)-20*math.log10(gain)) < .021, line
    assert gains == {0, .25, .5}
    print(path, "gain/cleanup PASS", windows, "windows,", silent, "fully silent,", gaps, "timestamp gaps")
