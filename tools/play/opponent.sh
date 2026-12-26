#!/usr/bin/env bash
# opponent.sh [haiku|sonnet|opus]         a new game: your city against another governor's, whom Claude leads (FORK.md "11.6z q1")
# opponent.sh again [haiku|sonnet|opus]   goes on with the last one: load a save from the menu
# Claude answers through the claude program, on the account it is signed in to; haiku without a word. When the game ends, a report
# says what he wanted and did. Look at nothing in the game's folder before that if you don't want to know.
# PLAYER_SAVE, OPPONENT_SAVE: the two cities a new game begins from; they are copied, never changed.
# C3_DATA: the Caesar III files (default ~/c3game), only read. GAMES: where the games are kept.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
C3_DATA="${C3_DATA:-$HOME/c3game}"
GAMES="${GAMES:-${XDG_DATA_HOME:-$HOME/.local/share}/c3-gov/opponent-played}"
PLAYER_SAVE="${PLAYER_SAVE:-$C3_DATA/Mediolanum 11-12-26 11-23.svx}"
OPPONENT_SAVE="${OPPONENT_SAVE:-$C3_DATA/Valentia 20-12-26 13-34.svx}"
fail() { echo "opponent.sh: $*" >&2; exit 1; }
[ "$(uname)" != Darwin ] || fail "this game runs on Linux only for now (battle.sh works on a Mac)"
AGAIN=
[ "${1:-}" != again ] || { AGAIN=1; shift; }
MODEL="${1:-}"
case "$MODEL" in ""|haiku) ID=claude-haiku-5-5 ;; sonnet) ID=claude-sonnet-5-6 ;; opus) ID=claude-opus-5-6 ;; *) sed -n 2,7p "$0" >&2; exit 2 ;; esac
mkdir -p "$GAMES" || fail "can't make $GAMES"
if [ -n "$AGAIN" ]; then
    DIR="$(ls -d "$GAMES"/*/features.json 2>/dev/null | tail -1)" # the names are dates
    [ -n "$DIR" ] || fail "there is no game in $GAMES yet"
    DIR="$(dirname "$DIR")"
    set -- --again "$DIR"
else
    [ -f "$PLAYER_SAVE" ] || fail "your city is missing: $PLAYER_SAVE (name another with PLAYER_SAVE)"
    [ -f "$OPPONENT_SAVE" ] || fail "his city is missing: $OPPONENT_SAVE (name another with OPPONENT_SAVE)"
    DIR="$GAMES/$(date +%Y-%m-%d_%H-%M-%S)"
    set -- "$PLAYER_SAVE" "$OPPONENT_SAVE" "$DIR"
fi
if [ -z "${MIND_SETTINGS:-}" ]; then
    MIND_SETTINGS="$DIR.settings.json"
    [ -n "$AGAIN" ] && [ -z "$MODEL" ] && [ -f "$MIND_SETTINGS" ] || echo "{\"model\": \"$ID\"}" > "$MIND_SETTINGS"
fi
C3_DATA="$C3_DATA" MIND_SETTINGS="$(realpath "$MIND_SETTINGS")" "$ROOT/tools/agent/opponent.sh" "$@"
code=$?
[ ! -d "$DIR/program" ] || python3 "$ROOT/tools/agent/opponent_report.py" "$DIR/program" | tee "$DIR/report.txt"
exit $code
