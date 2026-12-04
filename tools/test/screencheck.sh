#!/bin/sh
# Rung 3 of the testing ladder (CLAUDE.md): a scripted tour of the fork's screens, headless,
# with the mock AI. Screenshots land in $OUT (default /tmp/fork-screencheck), numbered in order.
# Usage: tools/test/screencheck.sh [save file name] [WIDTHxHEIGHT]
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
C3_DATA=${C3_DATA:-/home/claude/c3game}
SAVE=${1:-$(cd "$C3_DATA" && ls -t *.svx 2>/dev/null | head -1)}
SIZE=${2:-1280x800}
OUT=${OUT:-/tmp/fork-screencheck}
export HOME=${SCREENCHECK_HOME:-/tmp/fork-screencheck-home}
mkdir -p "$HOME" "$OUT"
# Augustus's own graphics (res/assets) must sit next to the binary, or new buildings and UI draw black
[ -e "$ROOT/build/assets" ] || ln -s ../res/assets "$ROOT/build/assets"
rm -f "$OUT"/*.png
W=${SIZE%x*}; H=${SIZE#*x}
LOG=$OUT/screencheck.log
touch "$LOG.start"
echo "Screen check on '$SAVE' at $SIZE, screenshots in $OUT"
set +e
xvfb-run -a -s "-screen 0 ${W}x${H}x24" env SDL_AUDIODRIVER=dummy FORK_AI_PROVIDER=mock \
    FORK_PLAYLOG=0 FORK_SCREENCHECK="$SAVE" timeout 300 "$ROOT/build/augustus" --fullscreen "$C3_DATA" > "$LOG" 2>&1
STATUS=$?
set -e
grep '\[fork screencheck\]' "$LOG" || tail -20 "$LOG"
# Number the screenshots in the order they were taken, wherever Augustus saved them
i=1
find "$C3_DATA" "$HOME" /tmp -maxdepth 3 -name 'city *.png' -newer "$LOG.start" 2>/dev/null | sort | while IFS= read -r f; do
    mv "$f" "$OUT/$(printf '%02d' $i).png"; i=$((i + 1))
done
ls "$OUT"
exit $STATUS
