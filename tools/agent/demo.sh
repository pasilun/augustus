#!/bin/sh
# Plays one year through c3 only (M1 test). Usage: tools/agent/demo.sh   (needs the Caesar III files in /home/claude/c3game)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
D=${DEMO_DIR:-/tmp/c3-agent-demo}; rm -rf "$D"; mkdir -p "$D/playbook"
cp "$ROOT"/tools/plays/notes.json "$ROOT"/tools/plays/recipes.json "$D/playbook/"
export FORK_AGENT_PLAYBOOK="$D/playbook" FORK_AGENT_DIR="$D" FORK_SIM_SAVE_OUT=/home/claude/c3runs/agent-demo.svx
C3="$ROOT/tools/agent/c3"
"$ROOT/tools/agent/start.sh" "Syracusae 03-12-26 21-40.svx" "$D" || exit 1
trap 'kill $(cat "$D/game.pid") 2>/dev/null' EXIT
S="$D/sizes.txt"; : > "$S"
run() { name=$1; shift; "$C3" "$@" > "$D/out.txt" || { echo "FAILED: $*"; cat "$D/out.txt"; exit 1; }
        echo "$name $(wc -c < "$D/out.txt")" >> "$S"; echo "--- c3 $*" | cut -c1-110; "${SHOW:-head}" -n ${N:-6} "$D/out.txt" | cut -c1-200; }
run status look status
N=12 run batch look "status; housing; advisor finance"
N=4 run housing look housing
N=3 run menu menu
run try try 6 '{"orders":[{"do":"tax","value":8}]}'
run act act '{"orders":[{"do":"tax","value":8}]}'
run recipe act recipe green_the_core
run orders act '{"orders":[{"do":"send_request"},{"do":"demolish","types":["well"],"x":60,"y":60,"radius":2,"max":1},{"do":"clear_for","type":"well","x":60,"y":60,"max_cost":100},{"do":"build","type":"well","x":60,"y":60,"reach":true},{"do":"aqueduct","from":"reservoir","to":"target","x":60,"y":60}]}'
run predict predict "House level will pass 6.5 within a year"
run journal1 journal add "Year 1: built wells; watch the clay."
for i in 1 2 3 4; do N=4 run advance advance 3; done
# quit and resume once: month counting, the journal and the history must go on
"$C3" quit | tail -2
"$ROOT/tools/agent/start.sh" --resume "$D" || exit 1
N=3 run resumed look status
grep -q 'month 13 of your governorship' "$D/out.txt" || { echo "FAILED: month counting did not continue after resume"; exit 1; }
N=2 run journal3 journal
# a theater where houses stand: judged with try, then done
RH='{"orders":[{"do":"replace_houses","type":"theater","x":70,"y":62,"radius":3,"max_houses":4}]}'
N=4 run tryreplace try 3 "$RH"
N=4 run replace act "$RH"
N=3 run supplyfood look "supply"
N=3 run search memory search money
run addnote memory add-note '{"id":"demo-note","topic":["demo"],"note":"A test note written by the demo."}'
run search2 memory search demo
run editnote memory edit-note demo-note '{"note":"A revised test note.","evidence":"demo run","confidence":"medium"}'
run addnote2 memory add-note '{"id":"demo-note2","topic":["demo"],"note":"A test note written by the demo, again."}'
N=4 run mlist memory list
N=6 run mtidy memory tidy
run mconf memory confidence demo-note up
run mmerge memory merge demo-note demo-note2
run mdown memory confidence demo-note down
for i in 1 2; do N=4 run advance6 advance 6; done
run review review
run journal2 journal
run final look status
"$C3" quit | tail -1
for i in $(seq 1 50); do kill -0 "$(cat "$D/game.pid")" 2>/dev/null || break; sleep 0.2; done
python3 "$ROOT/tools/agent/runsum.py" "$D" || exit 1
echo "sizes (chars per call):"; cat "$S" | tr '\n' ';'; echo
grep -c demo-note "$D/playbook/notes.json" | sed 's/^/test note in the copy: /'
git -C "$ROOT" diff --stat -- tools/plays | tail -1
