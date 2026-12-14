#!/usr/bin/env bash
set -euo pipefail

if (( $# < 1 || $# > 2 )) || [[ ! -f "$1/include/libavcodec/avcodec.h" ]]; then
    printf 'Usage: %s WINDOWS_FFMPEG_PREFIX [OUTPUT_DIRECTORY]\n' "$0" >&2
    exit 2
fi

repo_dir="$(cd -- "$(dirname -- "$0")/.." && pwd -P)"
ffmpeg="$(realpath -- "$1")"
output="${2:-$repo_dir/build/windows}"
sdk="$output/.support/sdk"
sdl=/usr/x86_64-w64-mingw32
sdl_sdk="$sdk/sdl2"
video_sdk="$sdk/ffmpeg"

python3 "$repo_dir/tools/stage-windows-sdk.py" "$repo_dir/build/msys2-qt" "$sdk"

mkdir -p "$sdl_sdk/"{bin,include,lib/cmake} "$video_sdk/"{bin,include,lib}
cp -R "$sdl/include/SDL2" "$sdl_sdk/include/"
cp -R "$sdl/lib/cmake/SDL2" "$sdl_sdk/lib/cmake/"
sed -i -e 's|"/usr/x86_64-w64-mingw32/|"${prefix}/|g' \
    -e 's|INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIR}"|INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIRS}"|g' \
    "$sdl_sdk/lib/cmake/SDL2/sdl2-config.cmake"
install -m 644 "$sdl/lib/"libSDL2*.a "$sdl_sdk/lib/"
install -m 644 "$sdl/bin/SDL2.dll" "$sdl_sdk/bin/"
install -m 644 /usr/share/licenses/mingw-w64-sdl2/LICENSE "$sdl_sdk/LICENSE"

cp -R "$ffmpeg/include/." "$video_sdk/include/"
for library in avcodec avformat avutil swscale swresample; do
    install -m 644 "$ffmpeg/bin/$library"-*.dll "$video_sdk/bin/"
    for import in "$ffmpeg/lib/lib$library.dll.a" "$ffmpeg/lib/$library.lib"; do
        if [[ -f "$import" ]]; then
            install -m 644 "$import" "$video_sdk/lib/"
        fi
    done
done
for notice in LICENSE README.txt; do
    if [[ -f "$ffmpeg/$notice" ]]; then
        install -m 644 "$ffmpeg/$notice" "$video_sdk/"
    fi
done
printf 'Windows compiler and SDK: %s\n' "$sdk"
