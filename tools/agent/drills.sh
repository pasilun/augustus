#!/bin/sh
# drills.sh: crises on a grown city; each drill has an expected answer in the first year. Needs FORK_DRILLS=1 (set here).
#   tools/agent/drills.sh [years]   results in /tmp/nm/drill-<name>/ and a PASS/FAIL line each (python3 tools/agent/drillscore.py)
cd "$(dirname "$0")/../.."
Y=${1:-2}
export FORK_DRILLS=1
S="Lugdunum 16-12-26 21-28.svx"
run() { N=$1; shift; D=/tmp/nm/drill-$N; rm -rf "$D"; mkdir -p "$D"; setsid python3 tools/agent/autopilot.py --save "$S" --dir "$D" --years "$Y" --drill "$1" >"$D.out" 2>&1 & sleep 2; }
run ceres '{"orders":[{"do":"drill","kind":"god_mood","god":0,"value":5}]}'
run neptune '{"orders":[{"do":"drill","kind":"god_mood","god":1,"value":5}]}'
run mercury '{"orders":[{"do":"drill","kind":"god_mood","god":2,"value":5}]}'
run mars '{"orders":[{"do":"drill","kind":"god_mood","god":3,"value":5}]}'
run venus '{"orders":[{"do":"drill","kind":"god_mood","god":4,"value":5}]}'
run favour '{"orders":[{"do":"drill","kind":"favour","value":8}]}'
run money '{"orders":[{"do":"drill","kind":"treasury","value":-3000}]}'
run food '{"orders":[{"do":"drill","kind":"food"}]}'
run water '{"orders":[{"do":"drill","kind":"destroy","type":90,"count":2}]}'
run fire '{"orders":[{"do":"drill","kind":"fire_risk","value":90}]}'
run collapse '{"orders":[{"do":"drill","kind":"damage_risk","value":190}]}'
run health '{"orders":[{"do":"drill","kind":"health","value":5}]}'
run crime '{"orders":[{"do":"drill","kind":"mood","value":-40}]}'
run labour '{"orders":[{"do":"drill","kind":"destroy","type":14,"count":6},{"do":"drill","kind":"destroy","type":15,"count":6},{"do":"drill","kind":"destroy","type":16,"count":6},{"do":"drill","kind":"destroy","type":17,"count":6},{"do":"drill","kind":"destroy","type":18,"count":6},{"do":"drill","kind":"destroy","type":19,"count":6},{"do":"drill","kind":"destroy","type":20,"count":6},{"do":"drill","kind":"destroy","type":21,"count":6}]}'
run defence '{"orders":[{"do":"drill","kind":"invasion","value":30}]}'
wait
