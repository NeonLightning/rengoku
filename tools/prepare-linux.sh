#!/usr/bin/env bash
set -euo pipefail

repo_dir="$(cd -- "$(dirname -- "$0")/.." && pwd)"
build_dir="$repo_dir/build"
install_dir="$build_dir/Rengoku-Launcher"
psprism_dir="$repo_dir/toolchain/psprism"
decrypt_dir="$build_dir/pspdecrypt"
decrypt_revision=c156627db7634d395c380c0a9589130f603307fc
jobs="${JOBS:-4}"

mkdir -p "$build_dir"
if [[ ! -d "$decrypt_dir/.git" ]]; then
  git clone https://github.com/John-K/pspdecrypt.git "$decrypt_dir"
fi
git -C "$decrypt_dir" checkout --detach "$decrypt_revision"
make -C "$decrypt_dir" CC=gcc CXX=g++ -j"$jobs"
make -C "$psprism_dir" BUILD_DIR="$build_dir/psprism" -j"$jobs" psprism

cmake -S "$repo_dir/launcher" -B "$build_dir/launcher" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$build_dir/launcher" --parallel "$jobs"

support="$install_dir/.support"
mkdir -p "$support/bin" "$support/game" "$support/toolchain/psprism"
mkdir -p "$support/game/platform/linux"
install -m 644 "$repo_dir/game/"{CMakeLists.txt,Makefile,project.toml} "$support/game/"
install -m 644 "$repo_dir/game/platform/linux/launch_options.hpp" "$support/game/platform/linux/"
cp -R "$psprism_dir/include" "$support/toolchain/psprism/"
cp -R "$psprism_dir/runtime" "$support/toolchain/psprism/"
cp -R "$psprism_dir/runtime" "$support/game/"
install -m 644 "$repo_dir/recomplauncher.json" "$install_dir/"
install -m 755 "$build_dir/launcher/rengoku-launcher" "$install_dir/Rengoku Launcher"
install -m 755 "$build_dir/psprism/bin/psprism" "$decrypt_dir/pspdecrypt" "$support/bin/"
printf 'Open %s and select your ISO or CSO.\n' "$install_dir/Rengoku Launcher"
