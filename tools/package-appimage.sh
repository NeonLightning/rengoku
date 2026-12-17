#!/usr/bin/env bash
set -euo pipefail
repo=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
input=
output="$repo/dist/rengoku-linux-x86_64.AppImage"
while (( $# )); do
    case "$1" in
        --input) input=$(realpath -e -- "${2:?Missing Linux archive}"); shift 2 ;;
        --output) output=$(realpath -m -- "${2:?Missing output path}"); shift 2 ;;
        -h|--help) echo "Usage: ./build.sh --package-appimage [--input LINUX.tar.gz] [--output PATH.AppImage]"; exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
done
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
if [[ -z "$input" ]]; then
    input="$tmp/linux.tar.gz"
    "$repo/build.sh" --package-linux --output "$input"
fi
tools="$repo/build/appimage-tools"
mkdir -p "$tools" "$(dirname -- "$output")"
fetch() {
    local path="$tools/$1" asset=$2 sha=$3
    if ! echo "$sha  $path" | sha256sum --check --status 2>/dev/null; then
        curl -fsSL --retry 2 -H 'Accept: application/octet-stream' \
            "https://api.github.com/repos/AppImage/$asset" -o "$tmp/$1"
        echo "$sha  $tmp/$1" | sha256sum --check
        install -m755 "$tmp/$1" "$path"
    fi
}
fetch appimagetool appimagetool/releases/assets/715388534 e8c1169c4af66c3184d7ee110713d4be04befe671fa358e2c1591ee840553b03
fetch runtime-x86_64 type2-runtime/releases/assets/657374641 617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46

# Use the sanitized Linux package, never a live development tree.
app="$tmp/AppDir"
mkdir "$app"
python3 - "$input" "$app" <<'EXTRACT'
import sys, tarfile
with tarfile.open(sys.argv[1], 'r:gz') as archive:
    archive.extractall(sys.argv[2], filter='data')
EXTRACT
if [[ -d "$app/Rengoku-Launcher" ]]; then app="$app/Rengoku-Launcher"; fi
test -x "$app/Rengoku Launcher"
test -f "$app/recomplauncher.json"
if [[ -e "$app/.support/rengoku" || -e "$app/.support/game/disc" || -e "$app/recompdata" ]]; then
    echo "Use a clean Linux release archive." >&2
    exit 1
fi
install -m755 "$repo/launcher/AppRun" "$app/"
install -m644 "$repo/launcher/"{rengoku.desktop,tools/rengoku.png,AppImage-LICENSE.txt} "$app/"
sha256sum "$input" | cut -d' ' -f1 > "$app/.bundle-id"
python3 - "$app/recomplauncher.json" <<'PY'
import json, pathlib, sys
path = pathlib.Path(sys.argv[1])
profile = json.loads(path.read_text())
for phase in ('prepare', 'start'):
    profile[phase]['program'] = ['rengoku-linux-x86_64.AppImage']
path.write_text(json.dumps(profile, indent=2, ensure_ascii=False) + '\n')
PY
python3 "$repo/tools/check-release.py" "$app"
ARCH=x86_64 "$tools/appimagetool" --appimage-extract-and-run --no-appstream \
    --runtime-file "$tools/runtime-x86_64" --comp zstd --mksquashfs-opt=-Xcompression-level --mksquashfs-opt=12 "$app" "$tmp/rengoku.AppImage"
install -m755 "$tmp/rengoku.AppImage" "$output"
echo "$output"
