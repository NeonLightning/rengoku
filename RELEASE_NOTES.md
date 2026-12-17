# Rengoku Native Port v0.5.1

[Open in RecompLauncher](https://recomplauncher.com/game/rengoku) or download the Windows x64 ZIP, Linux x86_64 tarball or Linux AppImage below. Extract archives into their own writable folder. Each package includes the build tools. Supply your own US PSP ISO (ULUS-10013).

- **Skip Easy Setup** now opens Rengoku Launcher using the same managed build, retained ISO and saves as Easy Setup. The AppImage stays in the managed installation.
- RecompLauncher groups the 14 settings under Graphics, Game options and Cheats. The profile identifies OpenGL and the original 272-line display.
- An explicit windowed choice takes priority over the Big Picture fullscreen default.
- Missing builds and overlapping sessions now have specific error messages.

Standalone installations retain their own data locations. If you previously used Skip Easy Setup, back up any standalone saves before updating. This release does not automatically migrate those files.

Tested on CachyOS with a fresh ISO build and managed launch checks. The Windows launcher was cross-compiled and its missing-build error was checked under Wine. Native Windows and Steam Deck remain unverified.
