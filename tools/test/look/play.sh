#!/bin/bash
# The governor's look loop (FORK_SIM_GOVERNANCE=look) with the answer-from-file provider: the Claude session plays
# the governor at no API cost. Answers are one JSON a line in a file, fed in order; each run replays the same
# deterministic months, so a run goes one request further per answer.
#   tools/test/look/play.sh <answers file> [save suffix, default 21-13] [months, default 12]
# Prints one line per quarter (requests, screens opened, characters sent, the same quarter's old briefing size)
# and, when the answers run out, the request waiting for the next answer ($OUT/ans/pending.txt). Append the next
# answer to the file and run again. BIN, DATA and OUT override the game, the Caesar III folder and the work folder.
D=$(cd "$(dirname "$0")" && pwd)
BIN=${BIN:-$D/../../../build/augustus}; DATA=${DATA:-/home/claude/c3game}; OUT=${OUT:-/tmp/look}
SCRIPT=$1; SAVE=${2:-21-13}; MONTHS=${3:-12}
A=$OUT/ans; rm -rf "$A"; mkdir -p "$A" "$OUT/home"
total=$(grep -c . "$SCRIPT"); n=0
while true; do
  env FORK_SIMULATE="Syracusae 03-12-26 $SAVE.svx" FORK_SIM_MONTHS=$MONTHS FORK_SIM_GOVERNANCE=look FORK_SIM_EVERY=3 \
    FORK_AI_PROVIDER=answers FORK_AI_ANSWERS="$A" FORK_LOGIC_ONLY=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    FORK_PLAYLOG=0 HOME="$OUT/home" "$BIN" "$DATA" 2>/dev/null | grep '^{' > "$OUT/out.jsonl"
  grep -q '"pending"' "$OUT/out.jsonl" || break
  [ $n -ge $total ] && break
  n=$((n+1)); h=$(sed -n 's/^hash: //p' "$A/pending.txt"); sed -n "${n}p" "$SCRIPT" | tr -d '\n' > "$A/$h.txt"
done
echo "answers used: $n of $total"
grep '"quarter"' "$OUT/out.jsonl" | python3 -c "
import sys, json
for l in sys.stdin:
    d = json.loads(l)
    print('Q%d requests=%d repeats=%d screens=%s chars=%d uncached=%d old_briefing=%d orders=%d' % (d['quarter'],
        d['requests'], d['repeats'], ','.join(d['looks']), d['chars'], d['new_chars'], d['old_chars'], d['done']))"
grep '"year"' "$OUT/out.jsonl" | tail -1 | cut -c1-200
grep -q '"pending"' "$OUT/out.jsonl" && echo "waiting for an answer: $A/pending.txt"
