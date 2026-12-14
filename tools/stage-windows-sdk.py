#!/usr/bin/env python3
"""Stage a relocatable Windows UCRT64 build SDK from MSYS2 packages."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import shutil
import subprocess
import tarfile
from urllib.request import urlopen

REPOSITORY = "https://mirror.msys2.org/mingw/ucrt64/"
PREFIX = "mingw-w64-ucrt-x86_64-"


def download(name, path, checksum=None):
    if not path.is_file():
        tmp = path.with_suffix(path.suffix + ".partial")
        with urlopen(REPOSITORY + name, timeout=90) as response, tmp.open("wb") as out:
            shutil.copyfileobj(response, out)
        tmp.replace(path)
    if checksum:
        with path.open("rb") as file:
            actual = hashlib.file_digest(file, "sha256").hexdigest()
        if actual != checksum:
            raise SystemExit(f"Checksum mismatch for {path}; remove it and retry")


def closure(database):
    records = {}
    with tarfile.open(database) as archive:
        for entry in archive:
            if entry.name.endswith("/desc"):
                fields = dict(
                    part.strip().split("\n", 1)
                    for part in archive.extractfile(entry).read().decode().split("\n\n")
                    if "\n" in part
                )
                records[fields["%NAME%"]] = fields
    pending = [PREFIX + name for name in ("gcc", "cmake", "ninja")]
    selected = {}
    while pending:
        name = pending.pop()
        if name in selected:
            continue
        pkg = records[name]
        selected[name] = pkg
        for dependency in pkg.get("%DEPENDS%", "").splitlines():
            pending.append(dependency.split("=", 1)[0].split(">", 1)[0].split("<", 1)[0])
    return [selected[name] for name in sorted(selected)]


def relocate_headers(sdk):
    # GCC finds C++ headers under include/c++, but its relocated Windows
    # system header search goes through the target triplet directory.
    target_include = sdk / "x86_64-w64-mingw32/include"
    target_include.mkdir(parents=True, exist_ok=True)
    for path in (sdk / "include").iterdir():
        if path.name == "c++":
            continue
        destination = target_include / path.name
        if path.is_dir() and destination.is_dir():
            shutil.copytree(path, destination, dirs_exist_ok=True)
            shutil.rmtree(path)
        else:
            path.replace(destination)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cache", type=Path)
    parser.add_argument("sdk", type=Path)
    args = parser.parse_args()
    args.cache.mkdir(parents=True, exist_ok=True)
    args.sdk.mkdir(parents=True, exist_ok=True)
    database = args.cache / "ucrt64.db"
    download(database.name, database)
    packages = closure(database)
    manifest = args.sdk / "msys2-packages.txt"
    package_list = "".join(
        f"{pkg['%NAME%']} {pkg['%VERSION%']} {pkg['%SHA256SUM%']} "
        f"{pkg.get('%BASE%', pkg['%NAME%'])}\n" for pkg in packages
    )
    required = ("bin/cmake.exe", "bin/ninja.exe", "bin/g++.exe",
                "x86_64-w64-mingw32/include/windows.h")
    if (manifest.is_file() and manifest.read_text() == package_list
            and all((args.sdk / file).is_file() for file in required)):
        return

    def fetch(package):
        filename = package["%FILENAME%"]
        path = args.cache / filename
        download(filename, path, package["%SHA256SUM%"])
        return path

    with ThreadPoolExecutor(max_workers=8) as workers:
        archives = list(workers.map(fetch, packages))
    for archive in archives:
        subprocess.run(
            ["tar", "--zstd", "-xf", archive, "-C", args.sdk,
             "--strip-components=1", "--exclude=*/share/man", "--exclude=*/share/doc",
             "--exclude=*/share/info", "--exclude=*/share/locale"],
            check=True,
        )
    relocate_headers(args.sdk)
    manifest.write_text(package_list)


if __name__ == "__main__":
    main()
