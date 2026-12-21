#!/bin/bash
# capture.sh [SCREEN...|grid]: text fixtures for the bench saves (grid: the scanned map, six saves): test/fork-saves/fixtures/<City>.<screen>.txt (text only, no pictures)
cd "$(dirname "$0")/../.."
SCREENS=${*:-"ratings finance housing messages scenario labour religion risk health military"}
declare -A SAVE=( [Lugdunum]="Lugdunum 16-12-26 21-28.svx" [Mediolanum]="Mediolanum 11-12-26 11-23.svx" [Tarsus]="Tarsus 18-12-26 20-36.svx" [Valentia]="Valentia 20-12-26 13-34.svx" [Syracusae]="Syracusae 03-12-26 21-40.svx" )
case " $SCREENS " in *" grid "*) SAVE[Mediolanum0912]="Mediolanum 09-12-26 18-22.svx";; esac
for c in "${!SAVE[@]}"; do
  D=/tmp/nm/capture-$c; rm -rf "$D"; mkdir -p "$D"
  tools/agent/start.sh "${SAVE[$c]}" "$D" >/dev/null 2>&1; sleep 8
  for s in $SCREENS; do
    if [ "$s" = grid ]; then
      FORK_AGENT_DIR="$D" python3 - "test/fork-saves/fixtures/$c.grid.json" <<'PY'
import json, os, sys
sys.path.insert(0, "tools/agent")
from ap import land, loop
json.dump(land.to_rows(loop.scan_map(dict(os.environ), 0, 162, 40)), open(sys.argv[1], "w"), indent=0)
PY
    else
      FORK_AGENT_DIR="$D" python3 tools/agent/c3 look $s > "test/fork-saves/fixtures/$c.$s.txt" 2>&1
    fi
  done
  FORK_AGENT_DIR="$D" python3 tools/agent/c3 quit >/dev/null 2>&1; sleep 2
done
