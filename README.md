# Rengoku Native Port

Rengoku Native Port is a native PC port (recompilation) of Rengoku: The Tower of Purgatory for the Sony PlayStation Portable (PSP). It runs on Linux and Windows.

<a href="https://recomplauncher.com/game/rengoku"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

To play, choose your own US PSP ISO or CSO (ULUS-10013) in RecompLauncher Easy Setup or Rengoku Launcher. Build once, then choose **Play** in RecompLauncher or **Run** in Rengoku Launcher. No game files are included.

[Launcher and in-game screenshots](screenshots/MENUS.md) · [Compare all seven graphics filters](screenshots/FILTERS.md)

## Download and play

Open [Rengoku in RecompLauncher](https://recomplauncher.com/game/rengoku) or download the [latest standalone release](https://github.com/NeonLightning/rengoku/releases/latest). Each package includes the launcher, compiler, and SDK. Choose the builder for your platform. The packages include PSPrism, pspdecrypt, CMake, Ninja and a C++ toolchain. You can build offline from your ISO without installing a compiler or PPSSPP. You still need a compatible operating system, graphics drivers and writable space for the local build.

| Platform | Download | Open |
| --- | --- | --- |
| CachyOS Linux x86_64 | [AppImage](https://github.com/NeonLightning/rengoku/releases/download/v0.5.3/rengoku-v0.5.3-linux-x86_64.AppImage) | Make executable and run directly |
| CachyOS Linux x86_64 | [Linux builder](https://github.com/NeonLightning/rengoku/releases/download/v0.5.3/rengoku-v0.5.3-linux-x86_64.tar.gz) | **Rengoku Launcher** |
| Windows x64 | [Windows builder](https://github.com/NeonLightning/rengoku/releases/download/v0.5.3/rengoku-v0.5.3-windows-x86_64.zip) | **Rengoku Launcher.exe** |

1. For the AppImage, enable **Allow executing file as program** in file properties. For the tar.gz or ZIP, extract the whole archive into its own empty writable folder. Keep the hidden `.support` directory beside the launcher.
2. Open the launcher and select your own US PSP ISO or CSO of *Rengoku: The Tower of Purgatory* (disc ID `ULUS10013`).
3. Click **Build** once. When the build finishes, click **Run**. Keep the ISO available for later sessions when using a standalone ISO build.

### Compressed discs

Select a **CISO v1** file (`.cso`) or the verified US ISO. The launcher, both source build commands and RecompLauncher Easy Setup accept either format. ZISO and CSO v2 are unsupported. Allow about 171 MiB of temporary space in addition to space for the retained ISO and the build.

Setup verifies the expanded ISO against the SHA-256 in [game/project.toml](game/project.toml) before translation. Standalone CSO imports keep `.support/game/disc.iso`. Managed installs keep `recompdata/game/disc.iso`. You can move the CSO after setup. Select the retained ISO to rebuild without expanding again. Standalone raw ISO builds still use your selected file directly.

### Launcher controls

| Action | Keyboard | Controller |
| --- | --- | --- |
| Move between controls | Up / Down | D-pad or left stick up / down |
| Adjust a value | Left / Right | D-pad or left stick left / right |
| Select, toggle or open a list | Enter | A |
| Go back or cancel | Esc | B |
| Previous / next control, including in the ISO picker | Shift+Tab / Tab | LB / RB |

Controller labels use the Xbox layout. Release the stick and buttons after switching back to the launcher to resume navigation. Use the keyboard for text entry.

### Linux AppImage

From the download folder, run the following commands once to make the AppImage executable and open it.

```sh
chmod +x rengoku-v0.5.3-linux-x86_64.AppImage
./rengoku-v0.5.3-linux-x86_64.AppImage
```

On first launch, the AppImage unpacks about 918 MiB of tools to `~/.local/share/rengoku/` (or `$XDG_DATA_HOME/rengoku/`). Allow extra space for the game build. Later launches reuse the tools. Standalone save states are in `.support/game/states/` under that folder. If FUSE is unavailable, use the Linux tar.gz or start the AppImage with `--appimage-extract-and-run`.

### Standalone layout

The extracted packages and the AppImage's writable folder keep the game and its data files in `.support/`. The launcher closes after starting the game. Use **Build log** to diagnose a failed build. Use [SHA256SUMS.txt](https://github.com/NeonLightning/rengoku/releases/download/v0.5.3/SHA256SUMS.txt) to verify the downloads.

The Linux builder was tested on CachyOS. The Windows OpenGL builder was tested under Wine on CachyOS.

To start a local build directly, run `./.support/rengoku` on Linux or `.support/rengoku.exe` on Windows. The game finds its extracted files, display preferences and saves under `.support/game/`. It starts a fresh game unless you pass `--load-state`. Use the launcher for automatic resume and startup options.

### Upgrading from an earlier preview

Extract the new builder into a separate folder and build once from your ISO or CSO. Back up your old save states and their previews before copying them into `.support/game/states/`. Keep your old folder until you have checked your saves.

## RecompLauncher

All three packages include a [RecompLauncher profile](recomplauncher.json). The AppImage embeds its profile at the root and uses `AppRun` after extraction. To try it locally, enable **Developer tools** in RecompLauncher under **Settings → Developers**, choose **Add a build**, and select the extracted folder containing that file. In Easy Setup, select your own **US PSP ISO (ULUS10013)**. The first setup builds the game locally. Play starts the game directly. Automatic window mode defaults to fullscreen in Big Picture and windowed on desktop. An explicit choice takes precedence.

**Skip Easy Setup** opens Rengoku Launcher inside the managed installation. Select your ISO or CSO and choose **Build**, then **Run**. Switching between the two setup methods uses the same retained disc, game build and saves. The GUI stores its own options in `recompdata/launcher.ini`. RecompLauncher's command-line settings apply when Easy Setup is enabled. A separate standalone installation keeps its existing data.

- The managed installation keeps a private ISO copy and generated game in `recompdata/game/` for play and future rebuilds. Repeating setup skips a current build.
- Save states live in `recompdata/states/`, memory stick data in `recompdata/ms0/` and logs in `recompdata/logs/`. Regular Rengoku Launcher sessions keep their existing paths.
- RecompLauncher exposes graphics, game options and all six cheats. Use **Esc** or **Guide** during play for the in-game settings and save browser.
- Disc verification uses the [Redump PSP data mirrored by Libretro](https://github.com/libretro/libretro-database/blob/master/metadat/redump/Sony%20-%20PlayStation%20Portable.dat). Setup also checks the disc ID. Compressed images may lack the raw ISO verification badge even when the expanded disc passes verification. The verified US disc is 178,978,816 bytes with CRC32 `B86F96E9`. A different checksum does not earn the verified badge.

**Builds from v0.5.0 onward** also expose all seven graphics filters and a 0–100% smoothing slider in RecompLauncher. Smoothing changes in steps of 10%. Leave the filter on **In-game setting** and the slider untouched to use your saved preferences. Managed sessions keep the last three setup and game logs in `recompdata/logs/`.

## In-game terminal

Press **Esc** or **Guide** to pause and open the terminal. Use the arrow keys, D-pad or left stick to navigate, **Enter / A** to select, and **Esc / B** to go back. Guide resumes from any page.

- **Graphics** previews changes on the paused frame. Left and right adjust settings. Filter and smoothing previews use the game shader. Display scaling and fullscreen show the framing, and render scale shows an estimate. Select a new scale with Enter or A to test it in motion. Confirm within 10 seconds or it reverts.
- **Audio** adjusts volume in 10% steps or toggles mute. Volume and fullscreen changes last for the session.
- **Save States** shows screenshots and timestamps, newest first. Create a new state or select one to load, overwrite or delete. The confirmation defaults to Cancel. Loading resumes play.
- **Quicksave** writes the current slot and keeps two previous versions.
- **Cheats** lets you toggle unlimited health, unlimited elixir, unlimited weapon usage, instant weapon cooldown, one-hit kills and one-hit full overkill. Use Enter / A or left and right. Instant cooldown clears heat and overheat lockouts while keeping attack animations intact. Full overkill fills the bar on a finishing hit. Enable both one-hit options to kill and fill the bar on the first damaging hit. In-game changes last for the current session. Saves can retain the resulting stats, so keep a separate state before experimenting.
- **Exit Game** asks for confirmation, then returns to the desktop without saving.

## Display and saves

Open **Settings** in the launcher to set defaults for future launches.

| Menu | Options |
| --- | --- |
| Graphics | Render scale, display scaling, filter, smoothing and fullscreen |
| Game Options | Audio, intro logos, tutorial playback and automatic save state loading |
| Cheats | Six independent switches, all off by default |

**Skip intro logos** is on by default. It skips the two publisher screens and keeps the opening movie. **Skip tutorial video** controls the separate video after name entry.

Render resolution controls 3D detail independently of window size. Choose 1× (480×272), 2× (960×544), 3× (1440×816), or 4× (1920×1088). **Fit** uses the largest picture that preserves the PSP aspect ratio. **Integer** uses the largest whole multiple of 480×272 that fits. **Stretch** fills the entire window or screen, changing the aspect ratio when needed.

**Graphics filter** defaults to Original. Choose Bilinear for softer scaling, Sharp Bilinear with or without scanlines, Advanced AA for edge smoothing, or LCD3x for an RGB grid. Scale2x works on a 480×272 pixel grid and can soften high-resolution detail. **Smoothing** softens the source image before applying the selected filter. Adjust it from 0% (default) to 100% in 10% steps. Scanlines and the LCD grid remain visible at full smoothing. These are custom OpenGL effects inspired by [Adrenaline’s filter menu](https://adrenaline.sarcasticat.com/docs/03-AdrenalineMenu/02-AdrenalineSettings.html).

| In-game shortcut | Action |
| --- | --- |
| Alt+Enter | Toggle fullscreen and windowed mode |
| F11 | Cycle through Fit, Integer, and Stretch and save immediately |
| F12 | Cycle graphics filters and save immediately |
| F9 / F10 | Lower / raise render resolution by one step, between 1× and 4× |
| Enter / A | Accept the preview within 10 seconds and save it for future runs |
| Escape / B | Cancel the preview immediately. It also reverts automatically after 10 seconds. |
| F5 | Quicksave and retain two earlier versions |
| F8 | Load the current quicksave |

**Autoload latest save state** is on by default. **Continue** loads the most recent state. Turn autoload off to start normally with **Run**. **Save States** lets you start a new game, load a specific state, keep a named copy of a quicksave, rename a named state, or delete a state and its preview after confirmation.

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

With the ISO or CSO selected, **Build** generates the game translation, import dispatch, and relocation data before compiling the native executable. Open **Settings** to choose **Graphics**, **Game Options** or **Cheats**. Turn **Skip tutorial video** off to watch the tutorial movie.

Source builds use installed system packages and graphics drivers. On CachyOS, `./build.sh --package-linux` prepares and packages the portable Linux builder without an ISO. It also needs `pacman-contrib` for `pactree`.

Run `./build.sh --package-appimage` to create a Linux AppImage without game data. The packaging script uses curl and verifies the downloaded AppImage tools by SHA-256. To reuse a clean Linux release archive, run `./build.sh --package-appimage --input /path/to/linux.tar.gz --output dist/rengoku-linux-x86_64.AppImage`.

For a release, use the same tarball as the AppImage input. The packaging scripts run `tools/check-release.py` on the staged folder. To check an unpacked download manually, run `python3 tools/check-release.py "/path/to/unpacked/folder"` from the matching source revision. Check the profile against the [RecompLauncher schema](https://recomplauncher.com/schema/recomplauncher.json) and test Easy Setup and Play using the [developer guide](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md).

After preparing the launcher, run `python3 tools/test-cso.py "/path/to/your disc.iso"` to test CISO import and invalid disc handling in a temporary installation.

Pass the ISO or CSO path to build the game from a terminal.

```sh
JOBS=8 ./build.sh "/path/to/your disc.iso"
```

The launcher and game are placed under `build/Rengoku-Launcher/`. The GUI and the terminal build use the same disc manifest and toolchain.

## Preparing a RecompLauncher release

Prepare the Windows SDK and launcher first using the Windows instructions below. Use a fresh directory for each version. The Linux tarball and Windows ZIP put `recomplauncher.json` first at the archive root beside the executable. The AppImage embeds the same settings with its own entry point.

```sh
tag=v0.5.3
out="dist/$tag"
mkdir -p "$out"
./build.sh --package-linux --output "$out/rengoku-$tag-linux-x86_64.tar.gz"
./build.sh --package-windows --output "$out/rengoku-$tag-windows-x86_64.zip"
./build.sh --package-appimage --input "$out/rengoku-$tag-linux-x86_64.tar.gz" --output "$out/rengoku-$tag-linux-x86_64.AppImage"
uv run --no-project --with jsonschema python tools/verify-release.py "$tag" "$out"
```

Packaging runs `tools/trim-sdk.py` on a clean staging directory. Linux keeps the shared libraries used by the build tools, launcher and game. Windows keeps the MinGW C++ toolchain, the required import libraries and their DLL dependencies. Both builders still include CMake and Ninja. After changing game dependencies, test a clean build from the packaged SDK on each platform.

Verification uses Python 3.12+, `unsquashfs`, the cached AppImage runtime, and the official schema. It extracts all three packages into temporary directories, compares the Linux payloads, and writes or checks `SHA256SUMS.txt`. Test Easy Setup on a fresh install before publishing. Only the three verified packages and checksums belong in the release assets. The catalog reads the published packages.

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
`Rengoku Launcher.exe` on Windows, select your ISO or CSO, click **Build**, then **Run**. The
launcher uses the same options and artwork as on Linux and starts the local
OpenGL `.support/rengoku.exe`. The output includes files from your disc and is for
local use.

The packaged Windows builder includes MinGW-w64, CMake, Ninja, SDL2, FFmpeg,
and the ISO tools under `.support/`. If you cross-build without supplying Qt,
use `.support/rengoku.exe`.

To prepare and package a Windows builder without an ISO, run these commands
on CachyOS. Packaging requires Python 3, tar with zstd support, and zip.

```sh
./build.sh --windows --prepare "/path/to/windows-ffmpeg" "/path/to/windows-qt"
./build.sh --package-windows
```

### Windows save states

Select a save state in the launcher or use **F5** to save and **F8** to load
`.support/game/states/slot1.rgs`. Choose a different path with `--state-file`,
or start from a saved state with `--load-state`.

```bat
".support/rengoku.exe" --load-state "C:\path\room.rgs" --disc-image "C:\path\disc.iso"
```

Version 3 save states from Linux can be loaded when they match the same game image and runtime format. The loader maps saved disc and memory stick paths to the current Windows workspace. Keep any corresponding files you need, and point `--disc-image` at your ISO if the state has an open raw disc handle. Active FMVs and writable guest files still prevent saving.

Windows defaults to inline XXH3 for runtime texture hashing, with `--texture-hash fnv` available for comparison. Save state identity still uses the existing stable hash.

## Cleanup and local files

Run `./cleanup.sh` to preview the cleanup. Close the development launcher and game and wait for any build to finish before running `./cleanup.sh --apply`. Cleanup removes compiler outputs, the local game translation and its cache, and the native game files for Linux and Windows under `build/`. It preserves the prepared launchers and SDKs, extracted disc files, ISOs, saves, settings, logs, and release archives.

A new checkout does not have or need a root `generated/` directory. Older development workspaces may still have `generated/rengoku/` with an original ISO, save states, and an older copy of the port. Inspect or archive that folder separately before removing it.

## Project layout

- `launcher/` contains the Qt front end and original artwork.
- `game/` contains the disc manifest, CMake configuration and native launch options.
- `toolchain/psprism/` contains the shared runtime and a modified snapshot of [PSPrism](https://github.com/anthonyhfm/psprism).
- `tools/` contains the platform setup, SDK and packaging scripts, and controller diagnostic utility.

The checkout contains no PSP disc images, game assets, generated translations, game binaries or reverse engineering dumps. All files generated from the ISO stay under the ignored `build/` directory. The game and its title belong to their respective rights holders. See [LICENSING.md](LICENSING.md) for source licensing and attribution.
