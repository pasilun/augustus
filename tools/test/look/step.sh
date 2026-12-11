#!/bin/bash
# One step of a model-played run through the answer-from-file mode, for an agent standing in for the LLM.
#   step.sh <run dir>                 show the request waiting for an answer (or the result if the run is over)
#   step.sh <run dir> '<answer>'      answer it, replay the run, and show the next request
# The run dir holds `config` (SAVE, MONTHS, MODE: look|strategist, optional GOALS file, GOALS_OUT). The rules
# (system text) are shown when they change. A strategist request (FORK_SIM_STRATEGIST=1) is announced and not
# shown unless SHOW_STRATEGIST=1, so a governor agent can hand it to the strategist agent.
D=$(cd "$(dirname "$0")" && pwd); R=$1; source "$R/config"
BIN=${BIN:-$D/../../../build/augustus}; DATA=${DATA:-/home/claude/c3game}; mkdir -p "$R/ans" "$R/home"
if [ $# -ge 2 ]; then
  h=$(sed -n 's/^hash: //p' "$R/ans/pending.txt"); printf '%s' "$2" > "$R/ans/$h.txt"
  echo "$2" | tr -d '\n' >> "$R/answers.txt"; echo >> "$R/answers.txt"
fi
env FORK_SIMULATE="Syracusae 03-12-26 $SAVE.svx" FORK_SIM_MONTHS=$MONTHS FORK_SIM_GOVERNANCE=$MODE FORK_SIM_EVERY=3 \
  ${EXTRA} FORK_AI_PROVIDER=answers FORK_AI_ANSWERS="$R/ans" ${GOALS:+FORK_SIM_GOALS=$GOALS} ${GOALS_OUT:+FORK_SIM_GOALS_OUT=$GOALS_OUT} \
  FORK_LOGIC_ONLY=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy FORK_PLAYLOG=0 HOME="$R/home" \
  "$BIN" "$DATA" 2>/dev/null | grep '^{' > "$R/out.jsonl"
if grep -q '"pending"' "$R/out.jsonl"; then
  sed -n '/^=== SYSTEM ===$/,/^=== STATE ===$/p' "$R/ans/pending.txt" | sed '1d;$d' > "$R/.system"
  if head -c 200 "$R/.system" | grep -q "chief strategist"; then
    if head -c 20 "$R/.system" | grep -q "SENIOR STRATEGIST"; then
      echo "=== STRATEGIST REQUEST (SENIOR): the senior strategist must answer this one ==="
    else
      echo "=== STRATEGIST REQUEST: the strategist must answer this one ==="
    fi
    [ -n "$SHOW_STRATEGIST" ] || exit 0
    cat "$R/.system"; echo "=== REQUEST ==="; sed -n '/^=== STATE ===$/,$p' "$R/ans/pending.txt" | sed '1d;/^=== QUESTION ===$/d'
    exit 0
  fi
  sum=$(md5sum < "$R/.system" | cut -c1-32)
  if [ "$sum" != "$(cat "$R/.rules_md5" 2>/dev/null)" ]; then
    echo "=== RULES (your system prompt from now on; they changed if you saw others before) ==="
    cat "$R/.system"; echo "$sum" > "$R/.rules_md5"
  fi
  echo "=== REQUEST ==="; sed -n '/^=== STATE ===$/,$p' "$R/ans/pending.txt" | sed '1d;/^=== QUESTION ===$/d'
else
  echo "=== RUN OVER ==="; grep -E '"quarter"|"year":-1|"year":2|"strategist"' "$R/out.jsonl" | cut -c1-400
fi
