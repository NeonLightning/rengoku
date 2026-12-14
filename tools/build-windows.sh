#!/usr/bin/env bash
set -euo pipefail

usage() {
    printf 'Usage: %s ISO WINDOWS_FFMPEG_PREFIX [WINDOWS_QT_PREFIX]\n' "$0"
    printf '       %s --prepare WINDOWS_FFMPEG_PREFIX [WINDOWS_QT_PREFIX]\n' "$0"
}

if [[ "${1:-}" == --help || "${1:-}" == -h ]]; then
    usage
    exit 0
fi

repo_dir="$(cd -- "$(dirname -- "$0")/.." && pwd -P)"
iso=
if [[ "${1:-}" == --prepare ]]; then
    shift
elif (( $# >= 2 )) && [[ -r "$1" && -f "$1" ]]; then
    iso="$(realpath -- "$1")"
    shift
else
    usage >&2
    exit 2
fi
if (( $# < 1 || $# > 2 )) || [[ ! -f "$1/include/libavcodec/avcodec.h" ]]; then
    usage >&2
    exit 2
fi

ffmpeg="$(realpath -- "$1")"
qt_prefix="${2:-${WINDOWS_QT_PREFIX:-}}"
if [[ -n "$qt_prefix" && ! -f "$qt_prefix/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
    printf 'Windows Qt 6 SDK missing from %s.\n' "$qt_prefix" >&2
    exit 2
fi
if [[ -z "$qt_prefix" && -f "$repo_dir/build/msys2-qt/ucrt64/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
    qt_prefix="$repo_dir/build/msys2-qt/ucrt64"
fi
if [[ -z "$iso" && ( -z "$qt_prefix" || ! -f "$qt_prefix/include/openssl/crypto.h" ||
      ! -f "$qt_prefix/include/zlib.h" ) ]]; then
    printf 'Preparing a Windows builder requires a Windows Qt SDK with OpenSSL and zlib.\n' >&2
    exit 2
fi
jobs=${JOBS:-4}
if [[ ! "$jobs" =~ ^[1-9][0-9]*$ ]]; then
    printf 'JOBS must be a positive integer.\n' >&2
    exit 2
fi
command -v x86_64-w64-mingw32-g++ >/dev/null

# Reuse the native host tools; they read the ISO on the build machine.
"$repo_dir/tools/prepare-linux.sh"
host_support="$repo_dir/build/Rengoku-Launcher/.support"
output="$repo_dir/build/windows"
game_dir="$output/.support/game"
mkdir -p "$game_dir/platform/linux"
install -m 644 "$repo_dir/game/"{CMakeLists.txt,Makefile,project.toml} "$game_dir/"
install -m 644 "$repo_dir/game/platform/linux/launch_options.hpp" "$game_dir/platform/linux/"
if [[ -n "$iso" ]]; then
    cp -R "$repo_dir/toolchain/psprism/runtime" "$game_dir/"

    export PSPRECOMP_TOOLCHAIN_ROOT="$repo_dir/toolchain/psprism"
    export PSPRECOMP_PSPDECRYPT="$host_support/bin/pspdecrypt"
    "$host_support/bin/psprism" hydrate --project "$game_dir" --input "$iso"

    cmake -S "$game_dir" -B "$game_dir/build/windows" -G Ninja \
        "-DCMAKE_TOOLCHAIN_FILE=$repo_dir/tools/mingw-x86_64.cmake" \
        "-DCMAKE_FIND_ROOT_PATH=/usr/x86_64-w64-mingw32;$ffmpeg" \
        -DCMAKE_BUILD_TYPE=Release -DRGL_DESKTOP_DIALOGS=OFF \
        "-DRGL_FFMPEG_ROOT=$ffmpeg" "-DRGL_GAME_OUTPUT_DIRECTORY=$output"
    cmake --build "$game_dir/build/windows" --target rengoku --parallel "$jobs"

fi

for dll in libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll; do
    dll_path=$(x86_64-w64-mingw32-g++ -print-file-name="$dll")
    if [[ ! -f "$dll_path" ]]; then
        dll_path="/usr/x86_64-w64-mingw32/bin/$dll"
    fi
    install -m 644 "$dll_path" "$output/$dll"
done

if [[ -n "$iso" ]]; then
cat > "$output/Run Rengoku.cmd" <<'CMD'
@echo off
pushd "%~dp0.support\game" || exit /b 1
"%~dp0rengoku.exe" --disc-root "%~dp0.support\game\disc" %*
set "result=%errorlevel%"
popd
exit /b %result%
CMD
printf 'Windows game: %s/rengoku.exe\n' "$output"
fi
if [[ -n "$qt_prefix" ]]; then
    "$repo_dir/tools/build-windows-launcher.sh" "$qt_prefix" "$output"
    if [[ -f "$qt_prefix/include/openssl/crypto.h" && -f "$qt_prefix/include/zlib.h" ]]; then
        qt_prefix="$(realpath -- "$qt_prefix")"
        psprism="$repo_dir/toolchain/psprism"
        support="$output/.support"
        decrypt="$repo_dir/build/pspdecrypt-windows"
        mkdir -p "$decrypt" "$support/bin" "$support/toolchain/psprism"
        git -C "$repo_dir/build/pspdecrypt" archive HEAD | tar -x -C "$decrypt"
        mkdir -p "$support/toolchain/pspdecrypt"
        git -C "$repo_dir/build/pspdecrypt" archive HEAD | tar -x -C "$support/toolchain/pspdecrypt"
        make -C "$psprism" CXX=x86_64-w64-mingw32-g++ \
            BUILD_DIR="$repo_dir/build/psprism-windows" -j"$jobs" psprism
        make -C "$decrypt" CC=x86_64-w64-mingw32-gcc CXX=x86_64-w64-mingw32-g++ \
            BIN=pspdecrypt.exe "CFLAGS=-O3 -I$qt_prefix/include" \
            "CXXFLAGS=-O3 -I$qt_prefix/include" "EXTRA_FLAG=-L$qt_prefix/lib" -j"$jobs"
        install -m 755 "$repo_dir/build/psprism-windows/bin/psprism.exe" \
            "$decrypt/pspdecrypt.exe" "$support/bin/"
        cp -R "$psprism/"{include,runtime} "$support/toolchain/psprism/"
        while read -r dll; do
            install -m 644 "$qt_prefix/bin/$dll" "$support/bin/"
        done < <(x86_64-w64-mingw32-objdump -p "$decrypt/pspdecrypt.exe" |
            awk '/DLL Name: (libcrypto|libz-|zlib)/ {print $3}')
        install -m 644 "$output/"lib{gcc_s_seh-1,stdc++-6,winpthread-1}.dll "$support/bin/"
        "$repo_dir/tools/bundle-windows-sdk.sh" "$ffmpeg" "$output"
    fi
    printf 'Windows launcher: %s/Rengoku Launcher.exe\n' "$output"
else
    printf 'Supply a Windows Qt SDK to build Rengoku Launcher.exe. The command-line entry is Run Rengoku.cmd.\n'
fi
