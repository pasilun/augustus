#!/bin/sh
# Starts the game as a tool server in the background. Usage: tools/agent/start.sh <save file name> <dir>
# The run save goes to /home/claude/c3runs. Then use: FORK_AGENT_DIR=<dir> tools/agent/c3 <tool> ...
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SAVE=${1:?save file name in the game folder}; DIR=${2:?dir}
C3_DATA=${C3_DATA:-/home/claude/c3game}
mkdir -p "$DIR/home" /home/claude/c3runs
DIR=$(cd "$DIR" && pwd)
rm -f "$DIR/request.json" "$DIR/response.txt"
echo "$DIR" > /tmp/c3-agent-dir
cd "$DIR"
env FORK_SIMULATE="$SAVE" FORK_SIM_GOVERNANCE=agent FORK_AGENT_DIR="$DIR" FORK_LOGIC_ONLY=1 FORK_PLAYLOG=0 \
    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy HOME="$DIR/home" \
    FORK_AGENT_PLAYBOOK="${FORK_AGENT_PLAYBOOK:-$ROOT/tools/plays}" \
    FORK_SIM_SAVE_OUT="${FORK_SIM_SAVE_OUT:-/home/claude/c3runs/agent-$(date +%H%M%S).svx}" \
    nohup "$ROOT/build/augustus" "$C3_DATA" > "$DIR/game.log" 2>&1 &
echo $! > "$DIR/game.pid"
for i in $(seq 1 600); do
    if grep -q '"agent":"ready"' "$DIR/game.log" && FORK_AGENT_DIR="$DIR" "$ROOT/tools/agent/c3" ping 2>/dev/null | grep -q ready; then echo "ready (pid $(cat "$DIR/game.pid"), dir $DIR)"; exit 0; fi
    kill -0 "$(cat "$DIR/game.pid")" 2>/dev/null || { echo "game exited:"; tail -3 "$DIR/game.log"; exit 1; }
    sleep 0.2
done
echo "not ready in 2 minutes"; exit 1
