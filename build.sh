#!/usr/bin/env bash
set -euo pipefail

usage() {
    printf 'Usage: %s [ISO_OR_CSO]\nWithout an ISO, build and prepare the launcher.\nWith an ISO or CSO, also build the native game. Set JOBS to control parallelism.\nUse --windows, --package-linux, --package-appimage, or --package-windows with --help for more options.\n' "$0"
}

repo_dir="$(cd -- "$(dirname -- "$0")" && pwd -P)"
case "${1:-}" in
    --windows) shift; exec "$repo_dir/tools/build-windows.sh" "$@" ;;
    --package-linux) shift; exec python3 "$repo_dir/tools/package-source.py" "$@" ;;
    --package-appimage) shift; exec "$repo_dir/tools/package-appimage.sh" "$@" ;;
    --package-windows) shift; exec "$repo_dir/tools/package-windows-builder.sh" "$@" ;;
esac

if [[ ${1:-} == --help || ${1:-} == -h ]]; then
    usage
    exit 0
fi
if (( $# > 1 )); then
    usage >&2
    exit 2
fi

jobs=${JOBS:-4}
if [[ ! "$jobs" =~ ^[1-9][0-9]*$ ]]; then
    printf 'JOBS must be a positive integer.\n' >&2
    exit 2
fi

if (( $# == 1 )); then
    if [[ ! -f "$1" || ! -r "$1" ]]; then
        printf 'ISO or CSO must be a readable file: %s\n' "$1" >&2
        exit 2
    fi
    iso="$(realpath -- "$1")"
fi

JOBS="$jobs" "$repo_dir/tools/prepare-linux.sh"
if (( $# == 0 )); then
    exit 0
fi

install_dir="$repo_dir/build/Rengoku-Launcher"
support_dir="$install_dir/.support"
game_dir="$support_dir/game"
export PSPRECOMP_TOOLCHAIN_ROOT="$support_dir/toolchain/psprism"
export PSPRECOMP_PSPDECRYPT="$support_dir/bin/pspdecrypt"

cd -- "$game_dir"
"$repo_dir/build/Rengoku-Launcher/Rengoku Launcher" --import-disc "$iso" "$game_dir/disc.iso"
if [[ "${iso,,}" == *.cso ]]; then iso="$game_dir/disc.iso"; fi
"$support_dir/bin/psprism" hydrate --project "$game_dir" --input "$iso"
cmake -S "$game_dir" -B "$game_dir/build/linux" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DRGL_DESKTOP_DIALOGS=OFF \
    "-DRGL_GAME_OUTPUT_DIRECTORY=$support_dir"
cmake --build "$game_dir/build/linux" --target rengoku --parallel "$jobs"
printf '%s\n' "$iso" > "$game_dir/disc-image.txt"
printf 'Built %s/rengoku\nOpen Rengoku Launcher to play.\n' "$support_dir"
