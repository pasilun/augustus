#!/bin/sh
# Offline test of driver.py with scripted replies (no model call, no key): needs the game data like selftest.
#   tools/agent/test_driver.sh [save file name]
# 1) one year = 4 play turns (the last one also reviews the year); the year's last turn is asked once for its Lessons entry, then the strategist runs (--strategist-every 1); resume skips done work
# 2) a tiny budget stops before the first call
SAVE=${1:-Syracusae 03-12-26 21-40.svx}
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
act='{"name":"act","arguments":{"orders":[]}}'; end='{"name":"end_turn","arguments":{}}'
cat > "$T/s.json" <<J
[[$act,$end],
 [$act,$end],
 [$act,$end],
 [$act,$end],
 [{"name":"journal_add","arguments":{"text":"Lessons and plan for next year: keep housing first."}},$end],
 [{"name":"journal_add","arguments":{"text":"Plan for next year: fix food. (strategist)"}},$end]]
J
[[$act,$end],
 [{"name":"escalate","arguments":{"reason":"test: housing flat"}},$act,$end],
 [{"name":"journal_add","arguments":{"text":"Plan for next year: fix food. (trigger plan)"}},$end],
 [{"name":"look","arguments":{"text":"status"}}],
 [$act,$end],
 [$act,{"name":"journal_add","arguments":{"text":"Lessons and plan for next year: keep housing first."}},$end]]
J
python3 "$ROOT/tools/agent/driver.py" --save "$SAVE" --dir "$T/r1" --playbook "$T/pb" \
    --years 1 --strategist-every 1 --model "scripted:$T/s.json" > "$T/o1" 2>&1
grep -E "^\[m|^turn|strategist|TOTALS" "$T/o1" | cut -c1-200
n=$(grep -c '"kind": "play"' "$T/r1/driver.jsonl"); r=$(grep -c '"kind": "review"' "$T/r1/driver.jsonl"); p=$(grep -c '"kind": "plan"' "$T/r1/driver.jsonl")
echo "calls: play $n review $r plan $p (expect 5 play-replies: 4 turns plus the asked-again reply, 0 review, 1 plan)"
python3 "$ROOT/tools/agent/driver.py" --save "$SAVE" --dir "$T/r2" --playbook "$T/pb2" --years 1 --max-dollars 0.0000001 \
    --model "scripted:$T/s.json" 2>&1 | grep -E "TOTALS" | cut -c1-220
