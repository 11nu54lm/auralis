#!/bin/sh
set -eu
cd "$(dirname "$0")"
case "${1:-}" in
  test|observe|music|room|calibrate|xm6|xm6test|tune|tunetest) mode=$1 ;;
  *) echo 'usage: ./probe.sh test | tunetest | tune [seconds] | xm6test | xm6 [seconds] | calibrate | room [seconds] | observe [seconds] | music [seconds]'; exit 2 ;;
esac
make
if [ "$mode" = tunetest ]; then
  python3 tone.py --tune
  set -- "$mode" "$PWD/build/tune.wav"
elif [ "$mode" = test ] || [ "$mode" = calibrate ] || [ "$mode" = xm6test ]; then
  python3 tone.py
  set -- "$mode" "$PWD/build/test.wav"
fi
log="$PWD/build/$mode-$(date +%Y%m%d-%H%M%S).log"
echo "$log"
open -n -W --stdout "$log" build/Auralis.app --args "$@"
cat "$log"
grep -Eq 'stereoActive=[1-9][0-9]* errors=0' "$log"
