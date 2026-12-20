#!/bin/sh
# apbench.sh ARM "FLAGS" YEARS : the autopilot on the five bench saves in parallel, into /tmp/nm/<arm>-<city>
# then: python3 tools/agent/apscore.py /tmp/nm/<arm>-*
cd "$(dirname "$0")/../.."
ARM=${1:?arm}; FLAGS=$2; YEARS=${3:-10}
for f in "Lugdunum 16-12-26 21-28.svx" "Mediolanum 11-12-26 11-23.svx" "Tarsus 18-12-26 20-36.svx" "Valentia 20-12-26 13-34.svx" "Syracusae 03-12-26 21-40.svx"; do
  [ -f "/home/claude/c3game/$f" ] || cp "test/fork-saves/$f" /home/claude/c3game/ 2>/dev/null
  city=${f%% *}; D=/tmp/nm/$ARM-$city; rm -rf "$D"; mkdir -p "$D"
  setsid python3 tools/agent/autopilot.py --save "$f" --dir "$D" --years "$YEARS" $FLAGS >"$D.out" 2>&1 &
  sleep 2
done
