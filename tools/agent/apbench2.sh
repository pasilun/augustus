#!/bin/sh
# apbench2.sh ARM "FLAGS" YEARS : the autopilot on 14 saves (several per city), 4 at a time, into /tmp/nm/<arm>-<city>-<hhmm>
# then: python3 tools/agent/apscore.py /tmp/nm/<arm>-*   (replicates: a default changes only when the TOTAL rises)
cd "$(dirname "$0")/../.."
ARM=${1:?arm}; FLAGS=$2; YEARS=${3:-6}
if ! grep -q '^## Step 7.*\[open\]\|^## Step 7.*\[done\]' tools/agent/PLAN-v5.md; then
  [ -n "$BENCH_REASON" ] || { echo "REFUSED: PLAN.md step 7 is not open (see apbench.sh)."; exit 1; }
fi
echo "$(date -u +%F) $ARM \"$FLAGS\" $YEARS reason: ${BENCH_REASON:-step 7} (apbench2)" >> tools/agent/bench-log.txt
n=0
while IFS= read -r f; do
  [ -f "/home/claude/c3game/$f" ] || cp "test/fork-saves/$f" /home/claude/c3game/ 2>/dev/null
  tag=$(echo "$f" | sed 's/\.svx//; s/ [0-9-]*-26 / /; s/ /-/g'); D=/tmp/nm/$ARM-$tag; rm -rf "$D"; mkdir -p "$D"
  setsid python3 tools/agent/autopilot.py --save "$f" --dir "$D" --years "$YEARS" $FLAGS >"$D.out" 2>&1 &
  n=$((n+1)); [ $((n % 4)) = 0 ] && wait
done <<LIST
Lugdunum 11-12-26 20-39.svx
Lugdunum 15-12-26 23-37.svx
Lugdunum 16-12-26 20-27.svx
Lugdunum 16-12-26 21-28.svx
Mediolanum 08-12-26 18-43.svx
Mediolanum 09-12-26 18-22.svx
Mediolanum 11-12-26 11-23.svx
Tarsus 16-12-26 22-03.svx
Tarsus 17-12-26 20-14.svx
Tarsus 18-12-26 20-36.svx
Valentia 19-12-26 22-52.svx
Valentia 20-12-26 13-34.svx
Syracusae 03-12-26 21-30.svx
Syracusae 03-12-26 21-40.svx
LIST
wait
echo done > /tmp/nm/$ARM.done
