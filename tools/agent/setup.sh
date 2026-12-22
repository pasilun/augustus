#!/bin/sh
# One-time setup on Linux (safe to run again): checks the libraries, puts a separate copy of the game files in ~/c3game, builds.
# The tests copy saves into that folder and leave files there, so it must not be the folder you play from.
set -e
cd "$(dirname "$0")/../.."; . tools/agent/env.sh
miss=""; for t in git cmake cc c++ python3 unzip pkg-config; do command -v $t >/dev/null || miss="$miss $t"; done
# --modversion, not --exists: --exists also wants every private dependency (.pc for fluidsynth's libsystemd) and then reports the library missing
for l in sdl2 SDL2_mixer libcurl; do pkg-config --modversion $l >/dev/null 2>&1 || miss="$miss $l"; done
if [ -n "$miss" ]; then
  echo "Missing:$miss"
  echo "Run: sudo apt-get install -y git build-essential cmake pkg-config python3 unzip libsdl2-dev libsdl2-mixer-dev libcurl4-openssl-dev"
  exit 1
fi
if ! ls "$C3_DATA"/[cC]3.sg2 >/dev/null 2>&1; then
  P=${C3_PARTS:-$(dirname "$C3_DATA")/c3-data}
  [ -d "$P" ] || git clone -q --depth 1 https://github.com/pasilun/c3-data "$P"
  mkdir -p "$C3_DATA"; Z=$(mktemp); cat "$P"/c3data.zip.part-a* > "$Z"; unzip -q -o "$Z" -d "$C3_DATA"; rm -f "$Z"
fi
mkdir -p "$C3_RUNS"
cmake -B build -DCMAKE_BUILD_TYPE=Release >/tmp/c3-cmake.log 2>&1 || { tail -5 /tmp/c3-cmake.log; exit 1; }
cmake --build build -j"$(nproc)" --target augustus >/tmp/c3-build.log 2>&1 || { grep -m5 'error' /tmp/c3-build.log; exit 1; }
[ -e build/assets ] || ln -s ../res/assets build/assets      # without Augustus' own data the same save plays differently
echo "ready: game files $C3_DATA, $(nproc) cores. Next: python3 tools/agent/bench.py quick --baseline"
