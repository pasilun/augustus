#!/usr/bin/env bash
# opponent.sh PLAYER.svx OPPONENT.svx [FOLDER]   starts a game against an opponent who decides for himself (FORK.md "11.6z k5")
# opponent.sh --again [FOLDER]                   goes on with the game in that folder: load a save from the menu
# Everything the two programs write is in FOLDER (default ~/c3opponent): links to the game's files, copies of the two saves and of
# the settings. The given saves and the player's own game folder are never changed. The opponent's program keeps the real HOME, so
# that the claude command line finds its sign-in by itself; only the game gets a HOME of its own.
# C3_DATA: the Caesar III files (default ~/c3game). C3_SETTINGS: where augustus.ini and augustus-hotkeys.ini are (default C3_DATA).
# A model leads his soldiers in battle (opponent_leads in features.json), LEADS_BATTLES=0: code does; BATTLE_MODEL: which, Sonnet without a word.
# MIND: claude (default) or fake. MIND_SETTINGS: a JSON file for opponent.py --mind-settings.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PATH="$PATH:$HOME/.local/bin:/opt/homebrew/bin:/usr/local/bin" # where claude may be
export PATH
real_path() { python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' "$1"; } # a Mac's own realpath wants the file to exist
C3_DATA="$(real_path "${C3_DATA:-$HOME/c3game}")"
SETTINGS="${C3_SETTINGS:-$C3_DATA}"
MIND="${MIND:-claude}"
fail() { echo "opponent.sh: $*" >&2; exit 1; }
[ -x "$ROOT/build/augustus" ] || fail "build the game first"
[ -e "$ROOT/build/assets" ] || ln -s ../res/assets "$ROOT/build/assets"
[ -f "$C3_DATA/c3.eng" ] || [ -f "$C3_DATA/C3.ENG" ] || fail "no Caesar III files in $C3_DATA (set C3_DATA)"
[ "$MIND" = fake ] || command -v claude >/dev/null || fail "the claude command line isn't installed"
if [ "${1:-}" = --again ]; then
    DIR="$(real_path "${2:-$HOME/c3opponent}")"
    [ -f "$DIR/features.json" ] || fail "no game in $DIR"
else
    [ $# -ge 2 ] || { sed -n 2,9p "$0" >&2; exit 2; }
    [ -f "$1" ] || fail "no save $1"
    [ -f "$2" ] || fail "no save $2"
    DIR="$(real_path "${3:-$HOME/c3opponent}")"
    [ ! -e "$DIR" ] || fail "$DIR is there already: --again goes on with it, or name another folder"
    mkdir -p "$DIR/home" "$DIR/program" "$DIR/visit" || fail "can't make $DIR"
    shopt -s nocasematch                 # C3.INF or c3.inf
    for f in "$C3_DATA"/*; do            # the game writes c3.inf and others: only what is never written is a link
        case "$(basename "$f")" in
            *.svx|*.sav|*.ini|*.jsonl|*.exe|*.dll|*.dylib|*.app|visit|config|savegames|screenshots|features.json|keys.json|app) ;;
            *.555|*.sg2|*.smk|*.eng|*.map|*.mapx) ln -s "$f" "$DIR/" ;;
            *) if [ -d "$f" ]; then ln -s "$f" "$DIR/"; elif [ "$(wc -c < "$f")" -lt 5000000 ]; then cp "$f" "$DIR/"; fi ;;
        esac
    done
    shopt -u nocasematch
    for f in augustus.ini augustus-hotkeys.ini; do [ -f "$SETTINGS/$f" ] && cp "$SETTINGS/$f" "$DIR/"; done
    cp "$1" "$DIR/start.svx" && cp "$2" "$DIR/opponent-start.svx" || fail "can't copy the saves"
    chmod u+w "$DIR"/*.svx
    python3 -c 'import json,sys; print(json.dumps({"opponent": True, "opponent_decides": True, "opponent_save": sys.argv[1], "opponent_leads": sys.argv[2] == "1"}))' \
        "$DIR/opponent-start.svx" "${LEADS_BATTLES:-1}" > "$DIR/features.json"
fi
exec 9> "$DIR/running"
# a Mac has no flock command; the lock belongs to the open file, so it stays when python3 has ended
python3 -c 'import fcntl; fcntl.flock(9, fcntl.LOCK_EX | fcntl.LOCK_NB)' 2> /dev/null || fail "a game is already running in $DIR"
GAME= PROGRAM= LEADER=
finish() {
    trap - EXIT INT TERM HUP
    [ -n "$GAME" ] && kill "$GAME" 2>/dev/null
    [ -n "$LEADER" ] && kill "$LEADER" 2>/dev/null && wait "$LEADER" 2>/dev/null
    [ -n "$PROGRAM" ] && kill "$PROGRAM" 2>/dev/null && wait "$PROGRAM" 2>/dev/null
}
trap finish EXIT
trap 'exit 130' INT TERM HUP
cd "$DIR" || exit 1
rm -f visit/clock visit/view visit/orders     # of the last time: the game writes them again
python3 "$ROOT/tools/agent/opponent.py" follow "$DIR/visit" "$DIR/program" --mind "$MIND" \
    ${MIND_SETTINGS:+--mind-settings "$MIND_SETTINGS"} >> program.log 2>&1 9>&- &
PROGRAM=$!
if grep -q '"opponent_leads": *true' "$DIR/features.json"; then # a model leads his soldiers in battle
    [ "$MIND" = fake ] && LEADS=--fake || LEADS="--model ${BATTLE_MODEL:-claude-sonnet-5-6}"
    python3 "$ROOT/tools/play/battle_mind.py" --war $LEADS "$DIR/visit" >> battles.log 2>&1 9>&- &
    LEADER=$!
fi
mkdir -p "$DIR/home/Library/Application Support"
env HOME="$DIR/home" CFFIXED_USER_HOME="$DIR/home" XDG_CONFIG_HOME="$DIR/home" XDG_DATA_HOME="$DIR/home" "$ROOT/build/augustus" ${GAME_ARGS:-} "$DIR" > game.log 2>&1 9>&- &
GAME=$!
echo "The game runs in $DIR. Load \"start\" from the menu; saves go there too."
wait "$GAME"; code=$?
GAME=
exit "$code"
