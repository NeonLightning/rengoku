#!/usr/bin/env python3
"""Verify final Rengoku downloads before publishing. Requires jsonschema and unsquashfs."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import tempfile
import zipfile

import jsonschema

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('version', help='Release tag such as v0.5.0')
parser.add_argument('directory', type=Path)
parser.add_argument('--schema', type=Path, help='Local copy of the official JSON schema')
args = parser.parse_args()
if not re.fullmatch(r'v[0-9]+\.[0-9]+\.[0-9]+', args.version):
    parser.error('expected vMAJOR.MINOR.PATCH')
repo = Path(__file__).resolve().parents[1]
base = args.directory.resolve()
prefix = 'rengoku-' + args.version
linux = base / (prefix + '-linux-x86_64.tar.gz')
windows = base / (prefix + '-windows-x86_64.zip')
image = base / (prefix + '-linux-x86_64.AppImage')
if args.schema:
    schema = json.loads(args.schema.read_text())
else:
    schema = json.loads(subprocess.check_output([
        'curl', '-fsSL', '--max-time', '30',
        'https://recomplauncher.com/schema/recomplauncher.json']))


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def check(folder):
    profile = json.loads((folder / 'recomplauncher.json').read_text())
    jsonschema.validate(profile, schema)
    subprocess.run([sys.executable, repo / 'tools/check-release.py', folder], check=True)


def verify_names(names, program):
    if names[:2] != ['recomplauncher.json', program] or len(set(names)) != len(names):
        sys.exit('Expected a unique root profile followed by the launcher')
    if any('..' in Path(name).parts or Path(name).is_absolute() or '\\' in name for name in names):
        sys.exit('Unsafe archive member')


with tempfile.TemporaryDirectory() as tmp:
    tar_root, zip_root, app_root = (Path(tmp) / name for name in ('linux', 'windows', 'appimage'))
    with tarfile.open(linux, 'r:gz') as tar:
        verify_names(tar.getnames(), 'Rengoku Launcher')
        tar.extractall(tar_root, filter='data')
    check(tar_root)
    with zipfile.ZipFile(windows) as archive:
        verify_names(archive.namelist(), 'Rengoku Launcher.exe')
        archive.extractall(zip_root)
    check(zip_root)
    # Read the SquashFS payload without executing the candidate.
    runtime_size = (repo / 'build/appimage-tools/runtime-x86_64').stat().st_size
    subprocess.run(['unsquashfs', '-no-progress', '-offset', str(runtime_size),
                    '-d', app_root, image], check=True, stdout=subprocess.DEVNULL)
    check(app_root)
    if (app_root / '.bundle-id').read_text().strip() != digest(linux):
        sys.exit('AppImage identifies a different tarball')
    if digest(app_root / 'AppRun') != digest(repo / 'launcher/AppRun'):
        sys.exit('AppImage has a stale entry point')
    if digest(app_root / 'Rengoku Launcher') != digest(tar_root / 'Rengoku Launcher'):
        sys.exit('Linux launchers differ')
    subprocess.run(['diff', '-qr', '--no-dereference', tar_root / '.support',
                    app_root / '.support'], check=True)

checks = ''.join(f'{digest(path)}  {path.name}\n' for path in (linux, windows, image))
sums = base / 'SHA256SUMS.txt'
if sums.exists() and sums.read_text() != checks:
    sys.exit('Existing checksums differ. Review the candidate before replacing them.')
if not sums.exists():
    sums.write_text(checks)
print(checks, end='')
