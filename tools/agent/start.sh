#!/bin/sh
# Starts the game as a tool server in the background.
#   tools/agent/start.sh <save file name> <dir>      a new run (the save is in the game folder)
#   tools/agent/start.sh --resume <dir>              continues a run that ended with `c3 quit` (reads <dir>/state.json)
# The run save goes to $C3_RUNS (env.sh). Then use: FORK_AGENT_DIR=<dir> tools/agent/c3 <tool> ...
# A resumed run keeps its dir: month-of-governorship counting, predictions, journal, history.jsonl and calls.log go on.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
RESUME=0
if [ "$1" = "--resume" ]; then RESUME=1; shift; fi
if [ $RESUME = 1 ]; then DIR=${1:?dir}; else SAVE=${1:?save file name in the game folder}; DIR=${2:?dir}; fi
. "$ROOT/tools/agent/env.sh"
mkdir -p "$DIR/home" "$C3_RUNS"
DIR=$(cd "$DIR" && pwd)
# no old game may still be listening in this dir: wait for it to exit (never kill it)
if [ -f "$DIR/game.pid" ] && kill -0 "$(cat "$DIR/game.pid")" 2>/dev/null; then
    for i in $(seq 1 100); do kill -0 "$(cat "$DIR/game.pid")" 2>/dev/null || break; sleep 0.2; done
    kill -0 "$(cat "$DIR/game.pid")" 2>/dev/null && { echo "the old game (pid $(cat "$DIR/game.pid")) is still running in $DIR; c3 quit first"; exit 1; }
fi
if [ $RESUME = 1 ]; then
    [ -f "$DIR/state.json" ] || { echo "no $DIR/state.json (the run must end with: c3 quit)"; exit 1; }
    SAVE=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["save"])' "$DIR/state.json")
    [ -n "$SAVE" ] && [ -f "$SAVE" ] || { echo "state.json names no run save that exists: '$SAVE'"; exit 1; }
    : "${FORK_AGENT_PLAYBOOK:=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1])).get("playbook",""))' "$DIR/state.json")}"
    : "${FORK_SIM_SAVE_OUT:=$SAVE}"
fi
rm -f "$DIR/request.json" "$DIR/request.json.tmp" "$DIR/response.txt" "$DIR/response.tmp"
echo "$DIR" > /tmp/c3-agent-dir
[ -e "$ROOT/build/assets" ] || ln -s ../res/assets "$ROOT/build/assets"   # without it the same save plays differently
cd "$DIR"
env FORK_SIMULATE="$SAVE" FORK_SIM_GOVERNANCE=agent FORK_AGENT_DIR="$DIR" FORK_LOGIC_ONLY=1 FORK_PLAYLOG=0 \
    FORK_AGENT_RESUME=$RESUME \
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME="$DIR/home" \
    FORK_AGENT_PLAYBOOK="${FORK_AGENT_PLAYBOOK:-$ROOT/tools/plays}" \
    FORK_SIM_SAVE_OUT="${FORK_SIM_SAVE_OUT:-$C3_RUNS/agent-$(date +%m%d-%H%M%S)-$$.svx}" \
    nohup "$ROOT/build/augustus" "$C3_DATA" > "$DIR/game.log" 2>&1 &
echo $! > "$DIR/game.pid"
for i in $(seq 1 600); do
    if grep -q '"agent":"ready"' "$DIR/game.log" && FORK_AGENT_DIR="$DIR" "$ROOT/tools/agent/c3" ping 2>/dev/null | grep -q ready; then echo "ready (pid $(cat "$DIR/game.pid"), dir $DIR)"; exit 0; fi
    kill -0 "$(cat "$DIR/game.pid")" 2>/dev/null || { echo "game exited:"; tail -3 "$DIR/game.log"; exit 1; }
    sleep 0.2
done
echo "not ready in 2 minutes"; exit 1
