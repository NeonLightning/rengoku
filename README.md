# Rengoku Native Port

An independent native Linux and Windows compatibility project for the PSP game *Rengoku: The Tower of Purgatory*. The repository contains the Qt launcher, PSPrism recompiler source, shared runtime and build configuration.

## Download and play

The [v0.2.0 preview](https://github.com/NeonLightning/rengoku/releases/tag/v0.2.0) includes the launcher, compiler, and SDK. Choose the builder for your platform.

| Platform | Download | Open after extracting |
| --- | --- | --- |
| CachyOS Linux x86_64 | [Linux builder](https://github.com/NeonLightning/rengoku/releases/download/v0.2.0/rengoku-builder-v0.2.0-linux-x86_64.tar.gz) | **Rengoku Launcher** |
| Windows x64 | [Windows builder](https://github.com/NeonLightning/rengoku/releases/download/v0.2.0/rengoku-builder-v0.2.0-windows-x86_64.zip) | **Rengoku Launcher.exe** |

1. Extract the entire archive into a writable folder.
2. Open the launcher and select your own US PSP ISO of *Rengoku: The Tower of Purgatory* (disc ID `ULUS10013`).
3. Click **Build** once. When the build finishes, click **Run**. Keep the ISO available for later sessions.

The launcher builds the game locally and puts the executable beside itself. Use **Build log** to diagnose a failed build. Use [SHA256SUMS.txt](https://github.com/NeonLightning/rengoku/releases/download/v0.2.0/SHA256SUMS.txt) to verify the downloads.

The Linux builder was tested on CachyOS. The Windows OpenGL builder was tested under Wine on CachyOS.

## Build from source on CachyOS x86_64

Install the development packages with Pacman.

```sh
sudo pacman -S --needed git base-devel cmake ninja qt6-base sdl2-compat libglvnd ffmpeg xxhash openssl zlib pkgconf
```

Clone the repository and prepare the launcher.

```sh
git clone https://github.com/NeonLightning/rengoku.git
cd rengoku
./build.sh
"./build/Rengoku-Launcher/Rengoku Launcher"
```

The preparation script builds PSPrism and the launcher. It fetches and builds the pinned revision of [pspdecrypt](https://github.com/John-K/pspdecrypt) under `build/`. To use more compile jobs, set `JOBS` when running the script.

With the ISO selected, **Build** generates the game translation, import dispatch, and relocation data before compiling the native executable. **Play tutorial video** enables the optional tutorial movie.

Source builds use installed system packages and graphics drivers. On CachyOS, `./build.sh --package-linux` prepares and packages the portable Linux builder without an ISO. It also needs `pacman-contrib` for `pactree`.

Pass the ISO path to build the game from a terminal.

```sh
JOBS=8 ./build.sh "/path/to/your disc.iso"
```

The launcher and game are placed under `build/Rengoku-Launcher/`. The GUI and the terminal build use the same disc manifest and toolchain.

## Windows x64 cross-build

On CachyOS, install the Linux build prerequisites above, an x86_64 MinGW-w64
C++ toolchain, and the MinGW SDL2 development package (`mingw-w64-sdl2`).
Provide Windows x64 SDKs for shared FFmpeg and Qt 6. Use a matching version
of Qt 6 on the Linux build machine for Qt's host tools. Include the Windows
OpenSSL and zlib development files in the Qt SDK prefix to package the ISO
build helpers.

```sh
JOBS=8 ./build.sh --windows "/path/to/your disc.iso" "/path/to/windows-ffmpeg" "/path/to/windows-qt"
```

Keep the entire `build/windows/` folder together. Open
`Rengoku Launcher.exe` on Windows, select your ISO, and click **Run**. The
launcher uses the same options and artwork as on Linux and starts the local
OpenGL `rengoku.exe`. The output includes files from your disc and is for
local use.

The packaged Windows builder includes MinGW-w64, CMake, Ninja, SDL2, FFmpeg,
and the ISO tools under `.support/`. If you cross-build without supplying Qt,
use `Run Rengoku.cmd`.

To prepare and package a Windows builder without an ISO, run these commands
on CachyOS. Packaging requires Python 3, tar with zstd support, and zip.

```sh
./build.sh --windows --prepare "/path/to/windows-ffmpeg" "/path/to/windows-qt"
./build.sh --package-windows
```

### Windows save states

Select a checkpoint in the launcher or use **F5** to save and **F8** to load
`.support/game/states/slot1.rgs`. Choose a different path with `--state-file`,
or start from a checkpoint with `--load-state`.

```bat
"Run Rengoku.cmd" --load-state "C:\path\room.rgs" --disc-image "C:\path\disc.iso"
```

Version 3 checkpoints from Linux can be loaded when they match the same game image and runtime format. The loader maps saved disc and memory stick paths to the current Windows workspace. Keep any corresponding files you need, and point `--disc-image` at your ISO if the state has an open raw disc handle. Active FMVs and writable guest files still prevent saving.

Windows defaults to inline XXH3 for runtime texture hashing, with `--texture-hash fnv` available for comparison. Checkpoint identity still uses the existing stable hash.

## Cleanup and local files

Run `./cleanup.sh` to preview the cleanup. Close the development launcher and game and wait for any build to finish before running `./cleanup.sh --apply`. Cleanup removes compiler outputs, the local game translation and its cache, and the native game files for Linux and Windows under `build/`. It preserves the prepared launchers and SDKs, extracted disc files, ISOs, saves, settings, logs, and release archives.

A new checkout does not have or need a root `generated/` directory. Older development workspaces may still have `generated/rengoku/` with an original ISO, save states, and an older copy of the port. Inspect or archive that folder separately before removing it.

## Project layout

- `launcher/` contains the Qt front end and original artwork.
- `game/` contains the disc manifest, CMake configuration and native launch options.
- `toolchain/psprism/` contains the shared runtime and a modified snapshot of [PSPrism](https://github.com/anthonyhfm/psprism).
- `tools/` contains the platform setup, SDK and packaging scripts, and controller diagnostic utility.

The checkout contains no PSP disc images, game assets, generated translations, game binaries or reverse engineering dumps. All files generated from the ISO stay under the ignored `build/` directory. The game and its title belong to their respective rights holders. See [LICENSING.md](LICENSING.md) for source licensing and attribution.
