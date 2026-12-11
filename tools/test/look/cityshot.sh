#!/bin/bash
# A picture of a whole city from a save: the game's own "full city" screenshot, taken headless, plus a smaller copy.
#   tools/test/look/cityshot.sh <save> <out.png> [width, default 1600] [crop x0,y0,x1,y1 as fractions, e.g. .4,.3,.8,.95]
ROOT=$(cd "$(dirname "$0")/../../.." && pwd); DATA=${DATA:-/home/claude/c3game}
SAVE=$1; OUT=$2; W=${3:-1600}; CROP=${4:-0,0,1,1}; H=/tmp/fork-cityshot-home; mkdir -p "$H"
[ -e "$ROOT/build/assets" ] || ln -s ../res/assets "$ROOT/build/assets"
touch "$H/.start"
HOME=$H xvfb-run -a -s "-screen 0 1280x800x24" env SDL_AUDIODRIVER=dummy FORK_AI_PROVIDER=mock FORK_PLAYLOG=0 \
  FORK_CITYSHOT="$SAVE" timeout 120 "$ROOT/build/augustus" --fullscreen "$DATA" > "$H/log" 2>&1
f=$(find "$DATA" "$H" -maxdepth 6 -name 'full city *.png' -newer "$H/.start" 2>/dev/null | head -1)
[ -n "$f" ] || { echo "no picture; see $H/log"; exit 1; }
mv "$f" "${OUT%.png}-full.png"
python3 -c "
from PIL import Image; import sys
im = Image.open(sys.argv[1]); w = int(sys.argv[3]); c = [float(v) for v in sys.argv[4].split(',')]
im = im.crop((int(c[0] * im.width), int(c[1] * im.height), int(c[2] * im.width), int(c[3] * im.height)))
im.resize((w, int(im.height * w / im.width))).save(sys.argv[2], optimize=True)
print(sys.argv[2], im.size)" "${OUT%.png}-full.png" "$OUT" "$W" "$CROP"
