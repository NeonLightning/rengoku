#!/usr/bin/env bash
set -euo pipefail

if [[ ${1:-} == --help || ${1:-} == -h ]]; then
    printf 'Usage: %s WINDOWS_QT_PREFIX [OUTPUT_DIRECTORY]\n' "$0"
    exit 0
fi
if (( $# < 1 || $# > 2 )) || [[ ! -f "$1/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
    printf 'Usage: %s WINDOWS_QT_PREFIX [OUTPUT_DIRECTORY]\n' "$0" >&2
    exit 2
fi

repo_dir="$(cd -- "$(dirname -- "$0")/.." && pwd -P)"
qt_prefix="$(realpath -- "$1")"
output="${2:-$repo_dir/build/windows}"
build_dir="$repo_dir/build/windows-launcher"
cmake -S "$repo_dir/launcher" -B "$build_dir" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    "-DCMAKE_TOOLCHAIN_FILE=$repo_dir/tools/mingw-x86_64.cmake" \
    "-DCMAKE_FIND_ROOT_PATH=$qt_prefix;/usr/x86_64-w64-mingw32" \
    "-DCMAKE_PREFIX_PATH=$qt_prefix" "-DQT_HOST_PATH=${QT_HOST_PATH:-/usr}"
cmake --build "$build_dir" --parallel "${JOBS:-4}"

plugin=
for path in "$qt_prefix"/{plugins,share/qt6/plugins}/platforms/qwindows.dll; do
    if [[ -f "$path" ]]; then
        plugin="$path"
        break
    fi
done
if [[ -z "$plugin" ]]; then
    printf 'The Qt prefix is missing the Windows platform plugin qwindows.dll.\n' >&2
    exit 1
fi

python3 "$repo_dir/tools/deploy-windows-launcher.py" \
    "$build_dir/Rengoku Launcher.exe" "$plugin" "$qt_prefix/bin" "$output"
