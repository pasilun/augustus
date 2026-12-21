#!/bin/sh
# parity.sh: the step 4 code against the code before step 4 (commit a433c6442), 2 years on the five grown saves, same flags.
# Not a bench: it only lists differences. Old code runs from a git worktree in /tmp/oldcode/wt (git worktree add /tmp/oldcode/wt a433c6442).
# Each side runs its five saves in parallel and the sides run one after the other.  Output: /tmp/nm/parity-{old,new}-<city>
cd "$(dirname "$0")/../.."
YEARS=${1:-2}
for side in old new; do
  if [ $side = old ]; then ROOT=/tmp/oldcode/wt; else ROOT=$(pwd); fi
  for f in "Lugdunum 16-12-26 21-28.svx" "Mediolanum 11-12-26 11-23.svx" "Tarsus 18-12-26 20-36.svx" "Valentia 20-12-26 13-34.svx" "Syracusae 03-12-26 21-40.svx"; do
    city=${f%% *}; D=/tmp/nm/parity-$side-$city; rm -rf "$D"; mkdir -p "$D"
    (cd "$ROOT" && python3 tools/agent/autopilot.py --save "$f" --dir "$D" --years "$YEARS" >"$D.out" 2>&1 &)
    sleep 2
  done
  while pgrep -f "autopilot.py --save" >/dev/null; do sleep 5; done
done
python3 tools/agent/parity.py
