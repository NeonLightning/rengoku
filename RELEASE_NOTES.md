# Rengoku Native Port v0.5.0

Open [Rengoku in RecompLauncher](https://recomplauncher.com/game/rengoku) or choose the Windows x64 ZIP, Linux x86_64 tarball or Linux AppImage. Extract archives into their own empty folder. Supply your own US PSP ISO (ULUS-10013). No game files are included.

- Choose from seven graphics filters and adjust smoothing in 10% steps in RecompLauncher.
- Easy Setup checks for updated runtime libraries before reusing a build. Interrupted builds can resume setup from the retained ISO.
- Managed installations keep the last three setup and gameplay logs.
- Linux builds use the bundled SDK as their compiler system root so the linker can find its development libraries without host development packages.
- Both archives now open directly to the launcher and its RecompLauncher profile. The Linux packages use the same runtime and include portable license files.

Back up your saves before upgrading. RecompLauncher keeps memory stick data and save states in `recompdata/ms0/` and `recompdata/states/`. For standalone upgrades keep your old installation until you have verified your saves.

Linux testing used CachyOS. Windows testing used Wine. Native Windows and Steam Deck remain unverified.
