#!/usr/bin/env bash
set -euo pipefail

usage() {
    printf 'Usage: %s [--apply]\nPreview which build outputs can be removed. Use --apply to remove them.\n' "$0"
}

if (( $# > 1 )); then
    usage >&2
    exit 2
fi

if (( $# == 1 )); then
    case "$1" in
        --apply) ;;
        --help|-h) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
fi

repo_dir="$(cd -- "$(dirname -- "$0")" && pwd -P)"
build_dir="$repo_dir/build"
paths=(
    "$build_dir/launcher"
    "$build_dir/psprism"
    "$build_dir/windows-launcher"
    "$build_dir/psprism-windows"
    "$build_dir/pspdecrypt-windows"
)
for platform in Rengoku-Launcher windows; do
    install_dir="$build_dir/$platform"
    game_dir="$install_dir/.support/game"
    paths+=(
        "$game_dir/build"
        "$game_dir/src/generated"
        "$game_dir/.psprecomp"
        "$install_dir/.support/guest_image.bin"
        "$install_dir/.support/relocations.bin"
        "$game_dir/disc-image.txt"
    )
done
paths+=("$build_dir/Rengoku-Launcher/.support/rengoku" "$build_dir/windows/.support/rengoku.exe")

# Check all parents before removing anything. A symlinked output directory
# could otherwise redirect cleanup to a user workspace.
for path in "${paths[@]}"; do
    parent="${path%/*}"
    if [[ "$(realpath -m -- "$parent")" != "$parent" ]]; then
        printf 'Cleanup stopped because this directory resolves through a symlink: %s\n' "$parent" >&2
        exit 1
    fi
done

found=false
for path in "${paths[@]}"; do
    if [[ -e "$path" || -L "$path" ]]; then
        found=true
        if [[ ${1:-} == --apply ]]; then
            rm -rf -- "$path"
            printf 'Removed %s\n' "${path#"$repo_dir/"}"
        else
            printf 'Would remove %s\n' "${path#"$repo_dir/"}"
        fi
    fi
done

if [[ "$found" == false ]]; then
    printf 'No build outputs to remove.\n'
elif (( $# == 0 )); then
    printf 'Run %s --apply to remove these outputs.\n' "$0"
fi
