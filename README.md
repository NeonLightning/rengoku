# Rengoku Native Port

An unofficial Linux compatibility project for *Rengoku: The Tower of Purgatory* on PSP. This repository contains the native Qt launcher, original launcher artwork, the game build configuration, the Linux command line option parser, and tools for local packaging and controller diagnostics.

## Build the launcher

On Linux, install a C++20 compiler, CMake, Ninja, and the Qt 6 Widgets development package (Qt 6.5 or newer). On CachyOS, the relevant packages are `gcc`, `cmake`, `ninja`, and `qt6-base`.

```sh
cmake -S launcher -B build/launcher -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/launcher
./build/launcher/rengoku-launcher
```

The launcher can open on its own. Its **Build** and **Run** buttons need the local game workspace described below.

## Local game build

A full build needs a user supplied ISO and a prepared private port workspace. The public `game/` directory contains the CMake configuration and the disc manifest for the US release (`ULUS10013`). The private workspace supplies the Linux import adapter, the compatible runtime, and the sources and assets generated locally from the ISO. This public checkout alone cannot build the game.

The launcher calls PSPrism to hydrate the local project, configures CMake and Ninja, and builds the native executable beside the launcher. The resulting executable and its data files are for local use. In a prepared builder installation, open **Rengoku Launcher**, choose your ISO, click **Build**, then use **Run** for subsequent sessions.

For maintainers with a complete private workspace on CachyOS x86_64, `tools/package-source.py` assembles the local launcher and SDK. Pass the private workspace root and the launcher compiled above:

```sh
python3 tools/package-source.py /path/to/private/workspace --launcher build/launcher/rengoku-launcher
```

The workspace must have the existing `generated/rengoku` layout and local `toolchain/psprism` and `toolchain/pspdecrypt` builds or sources as required by the packager. The script uses installed packages through `pacman` and `pactree`. Its output goes into the private workspace's `dist/` directory.

## Repository scope

The game title identifies the compatibility target. This project is independent of the game's rights holders. Supply your own PSP disc image. The public repository excludes disc images, game code, generated translations, import tables extracted from the executable, game assets, compiled game binaries, save states, and reverse engineering dumps. Licensing and credits are documented in [LICENSING.md](LICENSING.md).
