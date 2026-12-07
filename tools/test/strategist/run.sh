#!/bin/bash
# One strategist-test run (Empire mode step 2). Usage: run.sh <save suffix> <break> <none|plain|goals>
#   e.g. tools/test/strategist/run.sh 21-43 temples goals
# none = city left alone (free); plain = Haiku governs; goals = Haiku governs with goals-<save>-<break>.txt
# Output: $OUT/<save>-<break>-<mode>.jsonl (default OUT=/tmp/strategist); score with score_pillars.py $OUT
# MONTHS (default 24). BIN and DATA override the game binary and the Caesar III folder (Linux/cloud:
#   BIN=build/augustus DATA=/home/claude/c3game). Haiku costs about $0.006 per 24-month run.
D=$(cd "$(dirname "$0")" && pwd); OUT=${OUT:-/tmp/strategist}
BIN=${BIN:-$D/../../../build/augustus.app/Contents/MacOS/augustus}; DATA=${DATA:-$HOME/caesar3}
sv=$1; br=$2; mode=$3; tag=$sv-$br-$mode
gov=map; [ "$mode" = none ] && gov=none
h=$OUT/home-$tag; mkdir -p "$h"
env FORK_SIMULATE="Syracusae 03-12-26 $sv.svx" FORK_SIM_MONTHS=${MONTHS:-24} FORK_SIM_GOVERNANCE=$gov FORK_SIM_BREAK=$br \
  FORK_LOGIC_ONLY=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy FORK_PLAYLOG=0 HOME="$h" FORK_SIM_EVERY=3 \
  FORK_SIM_MODEL=anthropic/claude-haiku-5.5 FORK_SIM_REASONING=none FORK_SIM_MAX_TOKENS=8000 \
  $( [ "$mode" = goals ] && echo "FORK_SIM_GOALS=$D/goals-$sv-$br.txt" ) \
  "$BIN" "$DATA" 2>/dev/null | grep '^{' > "$OUT/$tag.jsonl"
