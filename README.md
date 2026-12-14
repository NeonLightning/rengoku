# Rengoku Native Port

An independent native Linux compatibility project for the PSP game *Rengoku: The Tower of Purgatory*. The repository contains the Qt launcher, PSPrism recompiler source, Linux runtime and build configuration.

## Build on CachyOS x86_64

Install the development packages:

```sh
sudo pacman -S --needed git base-devel cmake ninja qt6-base sdl2-compat libglvnd ffmpeg xxhash openssl zlib pkgconf
```

Clone this repository and prepare the launcher:

```sh
git clone https://github.com/NeonLightning/rengoku-native-port.git
cd rengoku-native-port
./tools/prepare-linux.sh
"./build/Rengoku-Launcher/Rengoku Launcher"
```

The preparation script builds PSPrism and the launcher. It fetches and builds the pinned revision of [pspdecrypt](https://github.com/John-K/pspdecrypt) under `build/`. To use more compile jobs, set `JOBS` when running the script.

Choose your own ISO of the US PSP release (disc ID `ULUS10013`) and click **Build**. PSPrism generates the game translation, import dispatch and relocation data from that ISO on your computer. The launcher then builds the native executable alongside itself. Click **Run** for subsequent sessions. Use **Build log** if a step fails. Use **Play tutorial video** to watch the optional tutorial movie.

The actual game build uses your installed system packages and graphics drivers. The legacy portable builder packager in `tools/package-source.py` is for maintainers with the older private workspace layout. It is not needed for the procedure above.

## Project layout

- `launcher/` contains the Qt front end and original artwork.
- `game/` contains the disc manifest, CMake configuration and native launch options.
- `toolchain/psprism/` contains the Linux runtime and a modified snapshot of [PSPrism](https://github.com/anthonyhfm/psprism).
- `tools/` contains the Linux setup script and controller diagnostic utility.

The checkout contains no PSP disc images, game assets, generated translations, game binaries or reverse engineering dumps. All files generated from the ISO stay under the ignored `build/` directory. The game and its title belong to their respective rights holders. See [LICENSING.md](LICENSING.md) for source licensing and attribution.
