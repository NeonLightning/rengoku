#!/usr/bin/env python3
"""Copy the runtime DLLs imported by the native launcher and its Windows plugin."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess


def close_dependencies(executable, plugin, qt_bin, output):
    candidates = {p.name.lower(): p for p in qt_bin.glob("*.dll")}
    # The game and the launcher use the same MinGW ABI. Reuse compiler DLLs
    # already deployed with the game if the Qt prefix does not supply them.
    for directory in (output, Path("/usr/x86_64-w64-mingw32/bin")):
        for path in directory.glob("*.dll"):
            candidates.setdefault(path.name.lower(), path)

    pending = [executable, plugin]
    copied = {}
    missing = set()
    while pending:
        path = pending.pop()
        dump = subprocess.check_output(
            ["x86_64-w64-mingw32-objdump", "-p", path], text=True
        )
        for name in re.findall(r"DLL Name:\s*([^\r\n]+)", dump):
            key = name.lower()
            if key in copied:
                continue
            if dependency := candidates.get(key):
                copied[key] = dependency
                pending.append(dependency)
            elif key.startswith(("lib", "qt6", "sdl2", "zlib")):
                missing.add(name)
    if missing:
        raise SystemExit("Missing launcher runtime DLLs: " + ", ".join(sorted(missing)))
    return copied.values()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    parser.add_argument("plugin", type=Path)
    parser.add_argument("qt_bin", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    dependencies = close_dependencies(args.exe, args.plugin, args.qt_bin, args.output)
    platforms = args.output / "platforms"
    platforms.mkdir(parents=True, exist_ok=True)
    for path in dependencies:
        destination = args.output / path.name
        if path.resolve() != destination.resolve():
            shutil.copy2(path, destination)
    shutil.copy2(args.plugin, platforms / "qwindows.dll")
    shutil.copy2(args.exe, args.output / "Rengoku Launcher.exe")


if __name__ == "__main__":
    main()
