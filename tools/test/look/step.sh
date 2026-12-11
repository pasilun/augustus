#!/bin/bash
# One step of a model-played run through the answer-from-file mode, for an agent standing in for the LLM.
#   step.sh <run dir>                 show the request waiting for an answer (or the result if the run is over)
#   step.sh <run dir> '<answer>'      answer it, replay the run, and show the next request
# The run dir holds `config` (SAVE, MONTHS, MODE: look|strategist, optional GOALS file, GOALS_OUT). The rules
# (system text) are shown with the first request only; they do not change within a run.
D=$(cd "$(dirname "$0")" && pwd); R=$1; source "$R/config"
BIN=${BIN:-$D/../../../build/augustus}; DATA=${DATA:-/home/claude/c3game}; mkdir -p "$R/ans" "$R/home"
if [ $# -ge 2 ]; then
  h=$(sed -n 's/^hash: //p' "$R/ans/pending.txt"); printf '%s' "$2" > "$R/ans/$h.txt"
  echo "$2" | tr -d '\n' >> "$R/answers.txt"; echo >> "$R/answers.txt"
fi
env FORK_SIMULATE="Syracusae 03-12-26 $SAVE.svx" FORK_SIM_MONTHS=$MONTHS FORK_SIM_GOVERNANCE=$MODE FORK_SIM_EVERY=3 \
  FORK_AI_PROVIDER=answers FORK_AI_ANSWERS="$R/ans" ${GOALS:+FORK_SIM_GOALS=$GOALS} ${GOALS_OUT:+FORK_SIM_GOALS_OUT=$GOALS_OUT} \
  FORK_LOGIC_ONLY=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy FORK_PLAYLOG=0 HOME="$R/home" \
  "$BIN" "$DATA" 2>/dev/null | grep '^{' > "$R/out.jsonl"
if grep -q '"pending"' "$R/out.jsonl"; then
  if [ ! -f "$R/.rules_shown" ]; then
    echo "=== RULES (your system prompt for every request of this run) ==="
    sed -n '/^=== SYSTEM ===$/,/^=== STATE ===$/p' "$R/ans/pending.txt" | sed '1d;$d'; touch "$R/.rules_shown"
  fi
  echo "=== REQUEST ==="; sed -n '/^=== STATE ===$/,$p' "$R/ans/pending.txt" | sed '1d;/^=== QUESTION ===$/d'
else
  echo "=== RUN OVER ==="; grep -E '"quarter"|"year":-1|"year":2|"goals"' "$R/out.jsonl" | cut -c1-400
fi
