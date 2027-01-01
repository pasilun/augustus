#!/bin/bash
# run.sh OUT [MARS_FAVOUR] : one hidden battle in the opponent's city, 96 of your men against his; build.sh first. OUT: a new folder.
# REAL=1: Sonnet leads him ($0.20 to 0.50); else ANSWERS=<file> with written orders (answers3.json: none, so the captain alone). PACE: ms a frame.
# C3_DATA: the folder with c3.eng and the two saves (default ~/caesar3 or ~/c3game), only read. BUILD: as for build.sh.
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../../.." && pwd)
DATA=${C3_DATA:-$HOME/caesar3}; [ -d "$DATA" ] || DATA=$HOME/c3game
B=${BUILD:-$ROOT/build-citytest}; GAME_FILE=$B/augustus; [ "$(uname)" = Darwin ] && GAME_FILE=$B/augustus.app/Contents/MacOS/augustus
ANSWERS=${ANSWERS:-$HERE/answers3.json}; ANSWERS=$(cd "$(dirname "$ANSWERS")" && pwd)/$(basename "$ANSWERS")
mkdir "$1" || exit 1
OUT=$(cd "$1" && pwd); D=$(mktemp -d)
for f in "$DATA"/*; do case "$f" in *.svx|*.sav|*.ini|*.app|*/savegames|*/visit|*/config|*/screenshots|*.json*) ;; *) ln -s "$f" "$D/" ;; esac; done
save() { if [ -f "$DATA/$1" ]; then cp "$DATA/$1" "$3"; else cp "${XDG_DATA_HOME:-$HOME/.local/share}/c3-gov/opponent-start/$2" "$3"; fi; }
save "Mediolanum 11-12-26 11-23.svx" mediolanum.svx "$D/start.svx" && save "Valentia 20-12-26 13-34.svx" valentia.svx "$D/his.svx" || exit 1
echo "{\"opponent\": true, \"opponent_save\": \"$D/his.svx\", \"opponent_leads\": true}" > "$D/features.json"
mkdir -p "$D/visit"
mkdir -p "$OUT" "$D/home/Library/Application Support"
touch "$OUT/started"
cd "$D" || exit 1
python3 "$ROOT/tools/play/battle_mind.py" --war ${REAL:+--model claude-sonnet-5-6} $([ -n "$REAL" ] || echo "--answers $ANSWERS") "$D/visit" > "$OUT/battles.log" 2>&1 &
LEADER=$!
env HOME="$D/home" CFFIXED_USER_HOME="$D/home" XDG_CONFIG_HOME="$D/home" XDG_DATA_HOME="$D/home" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    FORK_ATTACKCHECK=start.svx FORK_ATTACKCHECK_HIS=his.svx FORK_ATTACKCHECK_CONQUEST=ours,2,-1 FORK_ATTACKCHECK_PACE="${PACE:-8}" \
    FORK_OPPONENT_THOUGHTS=1 TMP_MARS="${2:-80}" TMP_SPIRIT=1 "$GAME_FILE" "$D" > "$OUT/game.log" 2>&1 &
GAME=$!
while kill -0 $GAME 2>/dev/null; do r=$(ps -o rss= -p $GAME); echo "$SECONDS $r" >> "$OUT/rss"; [ "${r:-0}" -gt 1000000 ] && { echo "over 1 GB, stopped"; kill -9 $GAME; }; sleep 2; done; wait $GAME
echo game=$?
kill "$LEADER" 2>/dev/null; wait "$LEADER" 2>/dev/null
cp -R "$D/visit" "$OUT/visit"
rm -rf "$D"
