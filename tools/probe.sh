#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
case "${1:-}" in
  test|observe|music|room|calibrate) mode=$1 ;;
  *) echo 'usage: tools/probe.sh test | calibrate | room [seconds] | observe [seconds] | music [seconds]'; exit 2 ;;
esac
make
if [ "$mode" = test ] || [ "$mode" = calibrate ]; then
  python3 tools/tone.py
  set -- "$mode" "$PWD/build/test.wav"
fi
log="$PWD/build/$mode-$(date +%Y%m%d-%H%M%S).log"
echo "$log"
open -n -W --stdout "$log" build/Auralis.app --args "$@"
cat "$log"
grep -Eq 'stereoActive=[1-9][0-9]* errors=0' "$log"
