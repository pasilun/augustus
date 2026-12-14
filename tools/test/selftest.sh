#!/bin/sh
# Rung 2 of the testing ladder (CLAUDE.md): the in-game self-test, headless, with the mock AI.
# Usage: tools/test/selftest.sh [--quick] [save file name]   (default: the newest .svx in the game folder)
# --quick skips the Emperor letters, old cities and Empire mode (they wait in real time); run the full test before
# any push to empire.
# Needs: the game built in build/, Xvfb, and the Caesar III files in $C3_DATA
# (default /home/claude/c3game). In a cloud session the files come from the private repo
# pasilun/c3-data: two zip parts, joined and unpacked into $C3_DATA. Never commit them here.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
C3_DATA=${C3_DATA:-/home/claude/c3game}
if [ ! -f "$C3_DATA/C3.sg2" ] && [ ! -f "$C3_DATA/c3.sg2" ]; then
    echo "No Caesar III files in $C3_DATA. In a cloud session: attach pasilun/c3-data, then" >&2
    echo "  cat c3-data/c3data.zip.part-a* > /tmp/c3data.zip && unzip -q /tmp/c3data.zip -d $C3_DATA" >&2
    exit 2
fi
SELFTEST_QUICK_FLAG=0
if [ "$1" = "--quick" ]; then SELFTEST_QUICK_FLAG=1; shift; fi
SAVE=${1:-$(cd "$C3_DATA" && ls -t *.svx 2>/dev/null | head -1)}
LOG=${LOG:-/tmp/fork-selftest.log}
export HOME=${SELFTEST_HOME:-/tmp/fork-selftest-home}
mkdir -p "$HOME"
[ -e "$ROOT/build/assets" ] || ln -s ../res/assets "$ROOT/build/assets"
echo "Self-test on '$SAVE' (mock AI), log in $LOG"
# Its own play log, so a real one (fork_play.jsonl) is never touched or counted
rm -f "$C3_DATA/fork_selftest_play.jsonl"
set +e
QUICK=0; [ "$SELFTEST_QUICK_FLAG" = 1 ] && QUICK=1
xvfb-run -a -s "-screen 0 1280x800x24" env SDL_AUDIODRIVER=dummy FORK_SELFTEST=1 FORK_SELFTEST_QUICK=$QUICK FORK_AI_PROVIDER=mock FORK_PLAYLOG=fork_selftest_play.jsonl \
    FORK_SELFTEST_CITY="$SAVE" timeout 900 "$ROOT/build/augustus" "$C3_DATA" > "$LOG" 2>&1
STATUS=$?
set -e
echo "checks ok: $(grep -c '\] ok' "$LOG"), failed: $(grep -c '\] FAIL' "$LOG")"
grep -E '\] FAIL' "$LOG" || true
tail -1 "$LOG"
exit $STATUS
