#!/usr/bin/env bash
# battle.sh <1-5> [old|llm]   a battle on an open field that you lead yourself (FORK.md "11.6z p7"). Without a number: the list.
# HELPS=true battle.sh 2: he also sends a free group to one that is threatened by too many (11.6z, not judged yet)
# C3_DATA: the Caesar III files (default ~/c3game); they and your settings are only read. The game runs in a temporary folder,
# which is removed at the end. Linux and macOS (bash 3.2, no GNU tools); on a Mac run tools/play/setup_mac.sh first.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
C3_DATA="${C3_DATA:-$HOME/c3game}"
MINE="${XDG_DATA_HOME:-$HOME/.local/share}/c3-gov"
LOGS="$MINE/battles-played"
fail() { echo "battle.sh: $*" >&2; exit 1; }
if [ "$(uname)" = Darwin ]; then
    GAME_FILE="$ROOT/build/augustus.app/Contents/MacOS/augustus" # its assets are in the bundle
    BUILD="tools/play/setup_mac.sh"
else
    GAME_FILE="$ROOT/build/augustus"
    BUILD="cmake --build build -j --target augustus"
fi
list() {
    cat <<'T'
Every group has 16 men. As red you have the game's own controls for legions: move, formations, back to the fort. As blue you have
the same: "back to fort" sends a group off over the edge of the map, where it is out of the battle. Blue flags stand where they are sent.
  1  Defend            you are red, defender: legionaries, infantry, horsemen, javelins and archers, one group each. He comes with the same
  2  Attack            you are blue, attacker: one group of each kind. He stands with the same in a line, goes for you once the fight has begun (*)
  3  Break his line    you are red, but go to him: 1 legionaries, 1 archers. He stands with 2 legionaries in a line (*)
  4  Break his column  you are red, but go to him: 1 legionaries, 1 horsemen, 1 archers, one group more than he.
                       He stands with 2 legionaries in a column (*)
  5  Open field        you are red: legionaries, horsemen and archers, one group each. He has the same and walks in: his archers
                       stop where they reach you, his horsemen go round your back once the fight has begun
  (*) He reacts: he takes cover from arrows, may charge the archers, and draws back a group about to break. With "old" after the
      number he only stands, as before: battle.sh 2 old
  battle.sh 2 llm: a mind outside the game leads red (battle_mind.py: Claude, at most 14 calls, seconds behind the battle)
T
}
N="${1:-}"
if [ -z "$N" ]; then
    list
    read -r -p "Which one? [1-5] " N || exit 1
fi
OLD="${2:-}"
case "$OLD" in ""|old|llm) ;; *) fail "after the number only \"old\" or \"llm\" is possible, not \"$OLD\"" ;; esac
[ "$OLD" != llm ] || [ "$N" = 2 ] || fail "a mind can only lead red in battle 2"
case "$N" in [1-5]) ;; *) list; fail "there is no battle \"$N\"" ;; esac
[ -x "$GAME_FILE" ] || fail "the game isn't built: $GAME_FILE is missing ($BUILD)"
[ "$(uname)" = Darwin ] || [ -e "$ROOT/build/assets" ] || fail "$ROOT/build/assets is missing: it is a link to ../res/assets"
[ -f "$C3_DATA/c3.eng" ] || [ -f "$C3_DATA/C3.ENG" ] ||
    fail "no Caesar III files in $C3_DATA. Say where the folder with c3.eng is: C3_DATA=\"/path/to/Caesar 3\" tools/play/battle.sh $N${OLD:+ $OLD}"
C3_DATA="$(cd "$C3_DATA" && pwd)"
FIELD="$C3_DATA/Mediolanum 09-12-26 18-22.svx"
[ -f "$FIELD" ] || FIELD="$MINE/battlefield.svx"
[ -f "$FIELD" ] || fail "the save with the field is missing: $FIELD (on a Mac tools/play/setup_mac.sh fetches it)"
PATH="$PATH:$HOME/.local/bin:/opt/homebrew/bin:/usr/local/bin" # where claude may be
export PATH
mkdir -p "$LOGS" || fail "can't make $LOGS"
DIR="$(mktemp -d "${TMPDIR:-/tmp}/c3-battle.XXXXXX")" || fail "can't make a temporary folder"
GAME=
MIND=
finish() {
    trap - EXIT INT TERM HUP
    [ -n "$MIND" ] && kill "$MIND" 2>/dev/null && wait "$MIND" 2>/dev/null
    [ -n "$GAME" ] && kill "$GAME" 2>/dev/null && wait "$GAME" 2>/dev/null
    rm -rf "$DIR" # links in it are removed, not what they point to
}
trap finish EXIT
trap 'exit 130' INT TERM HUP
mkdir -p "$DIR/home/Library/Application Support"
shopt -s nocasematch # C3.SG2 or c3.sg2
for f in "$C3_DATA"/*; do # as opponent.sh: only what is never written is a link
    case "$(basename "$f")" in
        *.svx|*.sav|*.ini|*.jsonl|*.exe|*.dll|*.dylib|*.app|visit|config|savegames|screenshots|features.json|keys.json|app) ;;
        *.555|*.sg2|*.smk|*.eng|*.map|*.mapx) ln -s "$f" "$DIR/" ;;
        *) if [ -d "$f" ]; then ln -s "$f" "$DIR/"; elif [ "$(wc -c < "$f")" -lt 5000000 ]; then cp "$f" "$DIR/"; fi ;;
    esac
done
for f in augustus.ini augustus-hotkeys.ini; do [ -f "$C3_DATA/$f" ] && cp "$C3_DATA/$f" "$DIR/"; done
cp "$FIELD" "$DIR/field.svx" && chmod u+w "$DIR/field.svx" || fail "can't copy the save"
if [ "$OLD" = old ]; then REACTS=false; else REACTS=true; fi
echo "{\"opponent\": true, \"opponent_reacts\": $REACTS, \"opponent_helps\": ${HELPS:-false}}" > "$DIR/features.json"
LOG="$LOGS/$(date +%Y-%m-%d_%H-%M-%S)-battle-$N.jsonl"
echo "Battle $N starts paused: give your orders, then unpause (P). Your orders and the men left each day are written to $LOG."
MIND_DIR=
[ "$OLD" != llm ] || [ -n "${MIND_ARGS:-}" ] || command -v claude > /dev/null || fail "the claude program is missing"
if [ "$OLD" = llm ]; then
    MIND_DIR="$DIR/mind"
    mkdir "$MIND_DIR"
    python3 "$ROOT/tools/play/battle_mind.py" ${MIND_ARGS:-} "$MIND_DIR" > "$DIR/mind.log" 2>&1 &
    MIND=$!
fi
cd "$DIR" || exit 1
env HOME="$DIR/home" CFFIXED_USER_HOME="$DIR/home" XDG_CONFIG_HOME="$DIR/home" XDG_DATA_HOME="$DIR/home" FORK_AI_PROVIDER=mock FORK_PLAYLOG=0 FORK_ATTACKCHECK= \
    FORK_PLAYBATTLE="$N" FORK_PLAYBATTLE_SAVE=field.svx FORK_PLAYBATTLE_LOG="$LOG" FORK_PLAYBATTLE_MIND="$MIND_DIR" FORK_PLAYBATTLE_NUMBER="${NUMBER:-$((RANDOM % 1000))}" \
    "$GAME_FILE" ${GAME_ARGS:---windowed} "$DIR" > "$DIR/game.log" 2>&1 &
GAME=$!
wait "$GAME"; code=$?
GAME=
[ -z "$MIND" ] || { kill "$MIND" 2>/dev/null; wait "$MIND" 2>/dev/null; MIND=; }
if [ -n "${KEEP:-}" ]; then # for tests
    mkdir -p "$KEEP" && find "$DIR" -maxdepth 2 -name "*.png" -exec cp {} "$KEEP/" \; ; cp "$DIR/game.log" "$KEEP/"
    [ -z "$MIND_DIR" ] || cp -r "$MIND_DIR" "$DIR/mind.log" "$KEEP/"
fi
[ -z "$MIND_DIR" ] || cp -r "$MIND_DIR" "${LOG%.jsonl}-mind" # its pictures and answers
result="$(grep '"result"' "$LOG" 2>/dev/null | tail -1)"
[ -n "$result" ] || result="The battle was not fought to its end."
echo "$result"
[ -z "$MIND_DIR" ] || python3 "$ROOT/tools/play/battle_mind.py" --report "$LOG" "$MIND_DIR"
[ $code -eq 0 ] || { grep -v '^INFO' "$DIR/game.log" | tail -5 >&2; fail "the game ended with code $code"; }
