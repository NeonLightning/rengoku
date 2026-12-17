#!/usr/bin/env bash
# Exercise the managed Linux GUI without using a real game, desktop or save.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
launcher=${1:-"$repo/build/launcher/rengoku-launcher"}
test -x "$launcher"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export APPDIR="$tmp/app" HOME="$tmp/home" RECOMPLAUNCHER_DATA="$tmp/player data"
export RECOMPLAUNCHER=1 RECOMPLAUNCHER_MODE=bigpicture QT_QPA_PLATFORM=xcb
unset APPIMAGE XDG_CONFIG_HOME XDG_DATA_HOME
mkdir -p "$APPDIR" "$HOME"
install -m755 "$launcher" "$APPDIR/Rengoku Launcher"
install -m755 "$repo/launcher/AppRun" "$APPDIR/AppRun"
rc=0
"$APPDIR/AppRun" --play 2>"$tmp/error" || rc=$?
test "$rc" = 20

game="$RECOMPLAUNCHER_DATA/game"
mkdir -p "$game/disc/PSP_GAME/USRDIR"
touch "$game/"{disc.iso,ready,guest_image.bin,relocations.bin,disc/UMD_DATA.BIN}
cat > "$game/rengoku" <<'GAME'
#!/bin/sh
pwd
printf '%s\n' "$@"
sleep 1
echo FINISHED
exit 7
GAME
chmod +x "$game/rengoku"

# The only input is sent to the default Run button on an isolated X server.
timeout 20 xvfb-run -a bash -eu <<'UI'
"$APPDIR/AppRun" &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
win=$(xdotool search --sync --onlyvisible --all --pid "$pid" --name '^Rengoku Launcher$' | head -1)
test "$(xdotool getwindowpid "$win")" = "$pid"
sleep 0.5
xdotool key --window "$win" space
rc=0
wait "$pid" || rc=$?
test "$rc" = 7
UI

log="$RECOMPLAUNCHER_DATA/logs/game.log"
test "$(grep -cx -- --fullscreen "$log")" = 1
grep -Fxq "$RECOMPLAUNCHER_DATA" "$log"
grep -Fxq "$RECOMPLAUNCHER_DATA/ms0" "$log"
grep -Fxq "$game/disc.iso" "$log"
grep -Fxq FINISHED "$log"
test -f "$RECOMPLAUNCHER_DATA/launcher.ini"
test ! -e "$HOME/.local/share/rengoku"
test ! -e "$HOME/.config/Rengoku"

rc=0
"$APPDIR/AppRun" --play --windowed || rc=$?
test "$rc" = 7
grep -Fxq -- --windowed "$log"
if grep -Fxq -- --fullscreen "$log"; then exit 1; fi
echo "Managed launch checks passed"
