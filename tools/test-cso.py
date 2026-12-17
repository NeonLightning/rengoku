#!/usr/bin/env python3
"""Exercise the native launcher with a verified player-owned disc, in isolation."""
from array import array
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import tomllib
import zlib

repo = Path(__file__).resolve().parents[1]
launcher = (Path(sys.argv[2]) if len(sys.argv) > 2 else
            repo / 'build/launcher/rengoku-launcher').resolve()
source = Path(sys.argv[1]).resolve()
manifest = tomllib.loads((repo / 'game/project.toml').read_text())
profile = json.loads((repo / 'recomplauncher.json').read_text())['inputs'][0]
assert {'cso', 'iso'} <= set(profile['formats'][0]['extensions'])
assert profile['dumps'][0]['size'] == source.stat().st_size
assert manifest['disc_id'] == 'ULUS10013'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


expected = manifest['input_sha256']
assert digest(source) == expected
with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    env = dict(os.environ, TMPDIR=work, RECOMPLAUNCHER_DATA=str(root / 'player'))
    target = root / 'Mixed sectors.CSO'
    retained = root / 'player/game/disc.iso'
    marker = retained.with_name('ready')
    save = root / 'player/states/test.rgs'
    # An odd final sector at this block size exercises the partial-block path.
    block = 1024 * 1024
    size = source.stat().st_size
    index = array('I')
    with source.open('rb') as disc, target.open('xb') as out:
        out.write(struct.pack('<4sIQIBBH', b'CISO', 0, size, block, 1, 2, 0))
        out.seek(24 + 4 * ((size + block - 1) // block + 1))
        while data := disc.read(block):
            packed = zlib.compress(data, level=1, wbits=-15)
            plain = len(index) % 5 == 0
            index.append((out.tell() >> 2) | (int(plain) << 31))
            out.write(data if plain else packed)
            out.write(bytes(-out.tell() % 4))
        index.append(out.tell() >> 2)
        first = (index[0] & 0x7fffffff) << 2
        if sys.byteorder != 'little':
            index.byteswap()
        out.seek(24)
        index.tofile(out)

    def run(*args):
        result = subprocess.run([launcher, *args], env=env, capture_output=True)
        assert not list(root.glob('rengoku-*.iso'))
        return result

    for path in (source, target):
        result = run('--import-disc', path, retained)
        assert result.returncode == 0, result.stderr
    assert digest(retained) == expected
    marker.write_bytes(b'original marker')
    save.parent.mkdir()
    save.write_bytes(b'original save')
    stamp = retained.stat().st_mtime_ns

    def reject(why=b'wrong-input game'):
        before = digest(target)
        for args in [('--import-disc', target, retained),
                     ('--prepare', f'--game={target}')]:
            result = run(*args)
            assert result.returncode and why in result.stderr, result.stderr
        assert digest(target) == before
        assert marker.read_bytes() == b'original marker'
        assert save.read_bytes() == b'original save'
        assert retained.stat().st_mtime_ns == stamp
        assert digest(retained) == expected

    for offset, value, why in [(first, None, b'SHA-256'), (20, b'\x02', b'Unsupported'),
                               (0, b'ZISO', b'Unsupported'), (24, bytes(4), b'Invalid'),
                               (28, bytes(4), b'Invalid'), (21, b'\xff', b'Invalid')]:
        with target.open('r+b') as out:
            out.seek(offset)
            old = out.read(len(value) if value else 1)
            out.seek(offset)
            out.write(value or bytes([old[0] ^ 1]))
        reject(why)
        with target.open('r+b') as out:
            out.seek(offset)
            out.write(old)
    with target.open('r+b') as out:
        out.truncate(30)
    reject()
    print('ISO, aligned CISO v1, expanded SHA-256 and rejection checks passed')
