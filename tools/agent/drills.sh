#!/bin/sh
# drills.sh: crises on a grown city; each drill has an expected answer in the first year. Needs FORK_DRILLS=1 (set here).
#   tools/agent/drills.sh [years]   results in /tmp/nm/drill-<name>/ and a PASS/FAIL line each (python3 tools/agent/drillscore.py)
cd "$(dirname "$0")/../.."
Y=${1:-2}
export FORK_DRILLS=1
S="Lugdunum 16-12-26 21-28.svx"
run() { N=$1; shift; D=/tmp/nm/drill-$N; rm -rf "$D"; mkdir -p "$D"; setsid python3 tools/agent/autopilot.py --save "$S" --dir "$D" --years "$Y" --drill "$1" >"$D.out" 2>&1 & sleep 2; }
run ceres '{"orders":[{"do":"drill","kind":"god_mood","god":0,"value":5}]}'
run favour '{"orders":[{"do":"drill","kind":"favour","value":8}]}'
run broke '{"orders":[{"do":"drill","kind":"treasury","value":-3000}]}'
run attack '{"orders":[{"do":"drill","kind":"caesar_attack","value":2}]}'
