#!/usr/bin/env bash
set -euo pipefail

repo_dir="$(cd -- "$(dirname -- "$0")/.." && pwd -P)"
source_dir="$repo_dir/build/windows"
usage() { printf 'Usage: %s [--output ZIP]\n' "$0"; }

if [[ "${1:-}" == --help || "${1:-}" == -h ]]; then
    usage
    exit 0
fi
if (( $# == 2 )) && [[ "$1" == --output ]]; then
    archive="$(realpath -m -- "$2")"
elif (( $# == 0 )); then
    archive="$repo_dir/dist/rengoku-windows-x86_64.zip"
else
    usage >&2
    exit 2
fi

if [[ ! -f "$source_dir/.support/sdk/msys2-packages.txt" ||
      ! -f "$source_dir/.support/sdk/x86_64-w64-mingw32/include/windows.h" ||
      ! -f "$source_dir/.support/sdk/ffmpeg/include/libavcodec/avcodec.h" ||
      ! -f "$source_dir/.support/bin/psprism.exe" ||
      ! -f "$source_dir/.support/bin/pspdecrypt.exe" ||
      ! -d "$source_dir/.support/toolchain/pspdecrypt" ]]; then
    printf 'Build the Windows launcher, ISO helpers, and SDK before packaging.\n' >&2
    exit 1
fi

mkdir -p "$(dirname -- "$archive")"
scratch="$(mktemp -d "$repo_dir/build/windows-package.XXXXXXXX")"
trap 'rm -rf -- "$scratch"' EXIT
stage="$scratch/Rengoku Launcher"
support="$stage/.support"
mkdir -p "$support/game/platform/linux"
python3 "$repo_dir/tools/deploy-windows-launcher.py" \
    "$source_dir/Rengoku Launcher.exe" "$source_dir/platforms/qwindows.dll" \
    "$source_dir" "$stage"
cp -a "$source_dir/.support/"{bin,sdk} "$support/"
mkdir -p "$support/toolchain/psprism"
cp -a "$source_dir/.support/toolchain/pspdecrypt" "$support/toolchain/"
cp -a "$repo_dir/toolchain/psprism/"{include,runtime} "$support/toolchain/psprism/"
install -m 644 "$repo_dir/game/"{CMakeLists.txt,Makefile,project.toml} "$support/game/"
install -m 644 "$repo_dir/game/platform/linux/launch_options.hpp" "$support/game/platform/linux/"
install -m 644 "$repo_dir/"{LICENSE,LICENSING.md,THIRD_PARTY_NOTICES.md,recomplauncher.json} "$stage/"
cat > "$stage/SDK-SOURCES.txt" <<'TEXT'
MinGW-w64, GCC, CMake, Ninja, and their dependencies:
  Package versions and checksums: .support/sdk/msys2-packages.txt
  Package sources: https://repo.msys2.org/mingw/sources/
  Build recipes: https://github.com/msys2/MINGW-packages
  Licenses: .support/sdk/share/licenses/
Qt and its Windows dependencies: https://packages.msys2.org/
SDL2: https://github.com/libsdl-org/SDL/tree/SDL2
  License: .support/sdk/sdl2/LICENSE
FFmpeg: upstream source reference and license shipped with the supplied SDK
  .support/sdk/ffmpeg/README.txt and .support/sdk/ffmpeg/LICENSE
PSP decryptor: .support/toolchain/pspdecrypt/
TEXT
cat > "$stage/READ ME.txt" <<'TEXT'
Extract the entire folder to a writable location.
Open Rengoku Launcher.exe and select your Rengoku PSP ISO.
Click Build once, then click Run. Keep your ISO available for Run.
The build log is at .support/game/logs/launcher-build.log.
TEXT
python3 "$repo_dir/tools/check-release.py" "$stage"
(cd "$scratch" && zip -q -5 -r "$scratch/builder.zip" "Rengoku Launcher")
mv -f -- "$scratch/builder.zip" "$archive"
printf '%s\n' "$archive"
