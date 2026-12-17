#!/usr/bin/env python3
"""Pack a clean staging tree with the profile first, next to the launcher."""
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import zipfile

stage, output = (Path(arg).resolve() for arg in sys.argv[1:])
windows = (stage / 'Rengoku Launcher.exe').is_file()
if not output.name.endswith('.zip' if windows else '.tar.gz') or output.is_relative_to(stage):
    sys.exit('Expected a matching platform archive outside the staging tree')
subprocess.run([sys.executable, Path(__file__).with_name('check-release.py'), stage], check=True)
profile = stage / 'recomplauncher.json'
launcher = stage / ('Rengoku Launcher.exe' if windows else 'Rengoku Launcher')
entries = [profile, launcher, *sorted(set(stage.iterdir()) - {profile, launcher})]
output.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
    archive = Path(tmp) / output.name
    if windows:
        subprocess.run(['zip', '-q', '-5', '-r', archive, *[p.name for p in entries]],
                       cwd=stage, check=True)
        with zipfile.ZipFile(archive) as z:
            if z.namelist()[:2] != [profile.name, launcher.name] or z.read(profile.name) != profile.read_bytes():
                sys.exit('Incorrect ZIP entry point or manifest')
    else:
        with tarfile.open(archive, 'w:gz', compresslevel=6) as tar:
            for entry in entries:
                tar.add(entry, arcname=entry.name)
        with tarfile.open(archive, 'r:gz') as tar:
            first = tar.next()
            if first.name != profile.name or tar.extractfile(first).read() != profile.read_bytes() or tar.next().name != launcher.name:
                sys.exit('Incorrect tar entry point or manifest')
    archive.replace(output)
print(output)
