#!/usr/bin/env bash
# setup_mac.sh   makes a Mac ready for tools/play/battle.sh. Safe to repeat. Installs nothing, needs no sudo, changes nothing in your
# Caesar III folder: it says what is missing, fetches the save with the field and builds the game in build/.
# C3_DATA: the folder with the Caesar III files (default ~/c3game).
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
C3_DATA="${C3_DATA:-$HOME/c3game}"
MINE="${XDG_DATA_HOME:-$HOME/.local/share}/c3-gov"
SAVE="$MINE/battlefield.svx"
fail() { echo "setup_mac.sh: $*" >&2; exit 1; }
[ "$(uname)" = Darwin ] || fail "this is for macOS; on Linux: tools/agent/setup.sh"
PATH="$PATH:$HOME/.local/bin:/opt/homebrew/bin:/usr/local/bin"
export PATH

# git and python3 in /usr/bin only ask to install the Xcode tools until those are there, so look for these first
xcode-select -p > /dev/null 2>&1 || fail "Apple's command line tools are missing. Run: xcode-select --install
Then run this again."
has_library() { # its header, where Homebrew or a framework puts it
    for place in /opt/homebrew/include/SDL2 /usr/local/include/SDL2 "/Library/Frameworks/$2.framework/Headers" "$HOME/Library/Frameworks/$2.framework/Headers"; do
        [ -f "$place/$1" ] && return 0
    done
    return 1
}
missing=""
has_library SDL.h SDL2 || missing="$missing sdl2"
has_library SDL_mixer.h SDL2_mixer || missing="$missing sdl2_mixer"
for tool in cmake git python3; do command -v "$tool" > /dev/null || missing="$missing $tool"; done
if [ -n "$missing" ]; then
    echo "Missing:$missing"
    command -v brew > /dev/null || echo "Homebrew is missing too: see https://brew.sh first."
    echo "Run: brew install$missing"
    echo "Then run this again."
    exit 1
fi
command -v claude > /dev/null || echo "Note: the claude program is missing. Only \"battle.sh 2 llm\" needs it: https://claude.com/claude-code, then run claude once to sign in."
[ -f "$C3_DATA/c3.eng" ] || [ -f "$C3_DATA/C3.ENG" ] || fail "no Caesar III files in $C3_DATA.
Say where the folder with c3.eng is: C3_DATA=\"/path/to/Caesar 3\" tools/play/setup_mac.sh"

if [ ! -f "$C3_DATA/Mediolanum 09-12-26 18-22.svx" ] && [ ! -f "$SAVE" ]; then
    echo "Fetching the save with the field ..."
    TMP="$(mktemp -d "${TMPDIR:-/tmp}/c3-save.XXXXXX")" || fail "can't make a temporary folder"
    trap 'rm -rf "$TMP"' EXIT
    # no question for a password: without a sign-in it fails at once
    if ! GIT_TERMINAL_PROMPT=0 git clone -q --depth 1 --filter=blob:none --no-checkout https://github.com/pasilun/c3-data "$TMP/repo" 2> "$TMP/error" ||
        ! GIT_TERMINAL_PROMPT=0 git -C "$TMP/repo" show HEAD:play/battlefield.svx > "$TMP/battlefield.svx" 2>> "$TMP/error" || [ ! -s "$TMP/battlefield.svx" ]; then
        tail -2 "$TMP/error" >&2
        fail "the save can't be fetched. It is in a private repository: sign in to GitHub on this Mac (brew install gh, gh auth login,
gh auth setup-git), then run this again. Or copy battlefield.svx to $SAVE yourself."
    fi
    mkdir -p "$MINE" && cp "$TMP/battlefield.svx" "$SAVE" || fail "can't write $SAVE"
fi

cd "$ROOT" || exit 1
mkdir -p build || exit 1
if [ ! -f build/CMakeCache.txt ]; then
    echo "Preparing the build ..."
    cmake -B build -DCMAKE_BUILD_TYPE=Release > build/setup-configure.log 2>&1 || { tail -15 build/setup-configure.log >&2; fail "cmake failed; all of it is in build/setup-configure.log"; }
fi
echo "Building the game (minutes the first time) ..."
cmake --build build -j "$(getconf _NPROCESSORS_ONLN)" --target augustus > build/setup-build.log 2>&1 ||
    { grep -m 10 'error' build/setup-build.log >&2; fail "the build failed; all of it is in build/setup-build.log"; }
[ -x build/augustus.app/Contents/MacOS/augustus ] || fail "the build ended, but build/augustus.app is missing"
data=""
[ "$C3_DATA" = "$HOME/c3game" ] || data="C3_DATA=\"$C3_DATA\" "
echo "Ready. To play against Claude, from $ROOT:"
echo "  ${data}tools/play/battle.sh 2 llm"
