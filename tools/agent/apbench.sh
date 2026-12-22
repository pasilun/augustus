#!/bin/sh
# apbench.sh ARM "FLAGS" YEARS : the autopilot on the six bench saves in parallel, into /tmp/nm/<arm>-<city>
# then: python3 tools/agent/apscore.py /tmp/nm/<arm>-*
cd "$(dirname "$0")/../.."
ARM=${1:?arm}; FLAGS=$2; YEARS=${3:-10}
# gate: the bench is step 7 of tools/agent/PLAN.md; before that it runs only with BENCH_REASON="..." (logged)
if ! grep -q '^## Step 7.*\[open\]\|^## Step 7.*\[done\]' tools/agent/PLAN.md; then
  [ -n "$BENCH_REASON" ] || { echo "REFUSED: PLAN.md step 7 is not open. Finish the current step (tools/agent/gate.py), or set BENCH_REASON=\"why\" (it is logged in tools/agent/bench-log.txt)."; exit 1; }
fi
# a game left over from a stopped run still writes into its directory (it ignores a plain kill)
if pgrep -f "build/augustus" >/dev/null; then
  echo "REFUSED: a game is still running (pgrep -fa build/augustus). Quit it, or kill -9 it if it hangs."; exit 1
fi
echo "$(date -u +%F) $ARM \"$FLAGS\" $YEARS reason: ${BENCH_REASON:-step 7}" >> tools/agent/bench-log.txt
for f in "Lugdunum 16-12-26 21-28.svx" "Mediolanum 11-12-26 11-23.svx" "Tarsus 18-12-26 20-36.svx" "Valentia 20-12-26 13-34.svx" "Syracusae 03-12-26 21-40.svx" "Mediolanum 09-12-26 18-22.svx"; do
  [ -f "/home/claude/c3game/$f" ] || cp "test/fork-saves/$f" /home/claude/c3game/ 2>/dev/null
  city=${f%% *}; case "$f" in "Mediolanum 09-12"*) city=Mediolanum0912;; esac; D=/tmp/nm/$ARM-$city; rm -rf "$D"; mkdir -p "$D"
  setsid python3 tools/agent/autopilot.py --save "$f" --dir "$D" --years "$YEARS" $FLAGS >"$D.out" 2>&1 &
  sleep 2
done
echo "started $ARM; score only when every run has DONE: python3 tools/agent/apscore.py /tmp/nm/$ARM-*"
