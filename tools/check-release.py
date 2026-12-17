#!/usr/bin/env python3
"""Check an unpacked Rengoku release before packing it for RecompLauncher."""
import json
from pathlib import Path
import sys
import tomllib

repo = Path(__file__).resolve().parents[1]
root = Path(sys.argv[1]).resolve()
windows = (root / 'Rengoku Launcher.exe').is_file()
app = (root / 'AppRun').is_file()
suffix = '.exe' if windows else ''
profile = json.loads((repo / 'recomplauncher.json').read_text())
if app:
    for phase in ('prepare', 'start'):
        profile[phase]['program'] = ['rengoku-linux-x86_64.AppImage']
if json.loads((root / 'recomplauncher.json').read_text()) != profile:
    sys.exit('Missing or outdated RecompLauncher profile')
program = 'Rengoku Launcher' + suffix
for phase in ('prepare', 'start'):
    if not app and program not in profile[phase]['program']:
        sys.exit(f'{phase} does not name {program}')
for name in (program, 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'SDK-SOURCES.txt',
             '.support/bin/psprism' + suffix, '.support/bin/pspdecrypt' + suffix,
             '.support/sdk/bin/g++' + suffix, '.support/game/project.toml',
             '.support/sdk/bin/ninja.exe' if windows else '.support/prebuilt/libRengokuRuntime.a'):
    if not (root / name).is_file():
        sys.exit(f'Missing release file: {name}')
for name in ('game/project.toml', 'game/platform/linux/launch_options.hpp', 'game/CMakeLists.txt',
             'toolchain/psprism/runtime/src/host/linux_frontend.cpp'):
    if (root / '.support' / name).read_bytes() != (repo / name).read_bytes():
        sys.exit(f'Stale release source: {name}')
project = tomllib.loads((repo / 'game/project.toml').read_text())
disc = next(item for item in profile['inputs'] if item['id'] == 'game')
if not {'iso', 'cso'} <= set(disc['formats'][0]['extensions']) or 'check' in disc:
    sys.exit('Expected ISO and CSO input without an ISO-only container check')
if project['input_sha256'].encode() not in (root / program).read_bytes():
    sys.exit('Launcher lacks the current verified disc SHA-256')
sdk = root / '.support/sdk'
if windows:
    for dll in ('libz-1.dll', 'zlib1.dll'):
        if dll.encode() in (root / program).read_bytes() and not (root / dll).is_file():
            sys.exit(f'Missing launcher dependency: {dll}')
    if not (root / 'SDL2.dll').is_file():
        sys.exit('Missing launcher SDL2.dll')
    for name in ('bin/cmake.exe', 'bin/ar.exe', 'bin/as.exe', 'bin/ld.exe',
                 'lib/libopengl32.a', 'lib/libxaudio2_9.a', 'lib/libstdc++.dll.a',
                 'sdl2/lib/libSDL2.dll.a', 'ffmpeg/include/libavcodec/avcodec.h'):
        if not (sdk / name).is_file():
            sys.exit(f'Missing Windows SDK file: {name}')
    if not any(sdk.glob('lib/gcc/*/*/cc1plus.exe')):
        sys.exit('Missing Windows C++ frontend')
else:
    for name in ('libz.so.1', 'libSDL2-2.0.so.0', 'libOpenGL.so', 'libavformat.so',
                 'libavcodec.so', 'libavutil.so', 'libswscale.so',
                 'qt6/plugins/platforms/libqxcb.so'):
        if not (sdk / 'usr/lib' / name).is_file():
            sys.exit(f'Missing Linux runtime dependency: {name}')
    wrapper = (root / '.support/sdk/bin/g++').read_text()
    if '--sysroot="$SDK_ROOT"' not in wrapper:
        sys.exit('Bundled Linux compiler must use its own sysroot')
    for name in ('usr/lib/libc_nonshared.a', 'usr/lib/libc.so', 'usr/bin/ld', 'usr/bin/ninja'):
        if not (root / '.support/sdk' / name).is_file():
            sys.exit(f'Missing Linux SDK file: {name}')
private = {'recompdata', 'disc', 'psp_game', 'states', 'ms0', 'logs', '.git',
           'guest_image.bin', 'relocations.bin', 'disc-image.txt', 'eboot.bin',
           'rengoku', 'rengoku.exe', 'filter.txt', 'render-scale.txt',
           'smoothing-percent.txt', 'display-scale.txt', '.pid'}
for path in root.rglob('*'):
    name = path.name.lower()
    if (name in private or name.endswith(('.iso', '.cso', '.chd', '.pmf', '.prx', '.rgs', '.log'))
            or path.match('**/src/generated/*')):
        sys.exit(f'Private content in release: {path.relative_to(root)}')
    if path.is_symlink() and (path.readlink().is_absolute() or
                              not path.resolve().is_relative_to(root) or not path.exists()):
        sys.exit(f'Nonportable link: {path.relative_to(root)}')
print(f'RecompLauncher package checked: {root.name}')
