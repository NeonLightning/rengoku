"""Reduce an isolated release stage to the tools used by the C++ build."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys


def remove(path):
    if path.is_symlink() or path.is_file():
        path.unlink()
    elif path.is_dir():
        shutil.rmtree(path)


def linux(stage, sdk):
    usr = sdk / 'usr'
    lib = usr / 'lib'
    # Resolve the launcher, Qt platform plugins, build tools and game imports.
    # Use the staged versions, including the OpenCL ICD loader. GPU drivers
    # are supplied by the host, as they must match the installed hardware.
    plugins = lib / 'qt6/plugins'
    for path in plugins.iterdir():
        if not path.name.startswith(('platforms', 'imageformats', 'xcbglintegrations',
                                     'wayland', 'platforminputcontexts')):
            remove(path)
    roots = [stage / 'Rengoku Launcher', *stage.glob('.support/bin/*'),
             *(p for p in usr.glob("bin/*") if p.is_file()), *lib.glob('gcc/*/*/cc1plus'),
             *lib.glob('gcc/*/*/collect2'), *lib.glob('gcc/*/*/liblto_plugin.so'),
             *lib.glob('qt6/plugins/**/*.so')]
    for name in ('SDL2', 'OpenGL', 'GL', 'avcodec', 'avformat', 'avutil',
                 'swscale', 'swresample', 'stdc++', 'atomic', 'OpenCL'):
        roots.append(lib / f'lib{name}.so')
    keep = set()
    env = dict(os.environ, LD_LIBRARY_PATH=str(lib), LC_ALL='C')
    for path in roots:
        if not path.is_file():
            raise SystemExit(f'Missing SDK input: {path}')
        keep.add(path.resolve())
        with path.open('rb') as stream:
            if stream.read(4) != b'\x7fELF':
                continue
        deps = subprocess.run(['ldd', path], env=env, text=True,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if 'not found' in deps.stdout or (deps.returncode and
                'not a dynamic executable' not in deps.stdout):
            raise SystemExit(f'Cannot resolve {path}: {deps.stdout}')
        for line in deps.stdout.splitlines():
            match = re.search(r'=> (.+) \(0x', line)
            if match:
                dependency = Path(match[1])
                if dependency.parent == Path('/usr/lib64'):
                    continue  # Host ELF interpreter.
                local = lib / dependency.name
                # Some packages install a private library behind a RUNPATH
                # or a symlink into a subdirectory. Place it on our loader path.
                if not local.exists():
                    if not dependency.is_relative_to('/usr/lib'):
                        raise SystemExit(f'Unbundled library: {dependency}')
                    shutil.copy2(dependency, local)
                if local.is_symlink() and local.resolve().parent != lib:
                    target = local.resolve()
                    local.unlink()
                    shutil.copy2(target, local)
                keep.add(local.resolve())
    for path in lib.iterdir():
        if path.is_symlink() or path.resolve() in keep:
            continue
        if path.is_dir() and path.name in {'gcc', 'pkgconfig', 'qt6', 'gconv'}:
            continue
        if path.name.endswith('.o') or path.name in {
                'libc.so', 'libm.so', 'libc_nonshared.a', 'libmvec.so.1',
                'libpthread.a', 'libdl.a', 'librt.a', 'libc.so.6',
                'ld-linux-x86-64.so.2', 'libm.so.6', 'libmvec_nonshared.a'}:
            continue
        remove(path)
    # Keep libc, kernel, C++ and the game-facing API headers.
    headers = set(subprocess.check_output(
        ['pacman', '-Qlq', 'glibc', 'linux-api-headers', 'gcc'], text=True).splitlines())
    for path in (usr / 'include').iterdir():
        if path.name in {'c++', 'SDL2', 'SDL3', 'GL', 'KHR', 'libavcodec',
                         'libavformat', 'libavutil', 'libswscale', 'libswresample',
                         'xxhash.h', 'zlib.h', 'zconf.h'}:
            continue
        if '/usr/include/' + path.name + ('/' if path.is_dir() else '') not in headers:
            remove(path)
    for path in sdk.rglob('*'):
        if path.is_symlink() and not path.exists():
            path.unlink()


def windows(sdk):
    # The runtime still builds locally. Keep the native CRT, C++ headers,
    # import libraries, CMake modules and compiler helper programs.
    # MinGW supplies a duplicate set of binutils in the target directory.
    # GCC falls back to bin/ on PATH, which the launcher sets for every step.
    remove(sdk / 'x86_64-w64-mingw32/bin')
    tools = {'cmake', 'ninja', 'g++', 'as', 'ar', 'ld', 'nm', 'ranlib',
             'objdump', 'windres', 'gcc'}
    # CMake's default Windows libraries, runtime targets and MinGW startup
    # libraries. FFmpeg and SDL import libraries live in their own trees.
    imports = set('''advapi32 comdlg32 gdi32 kernel32 ole32 oleaut32 shell32 user32
        uuid winspool opengl32 xaudio2_9 mingw32 mingwex mingwthrd moldname
        m msvcrt msvcrt-os ucrt ucrtbase vcruntime140 gcc_s stdc++ stdc++.dll
        pthread pthread.dll winpthread winpthread.dll supc++ ws2_32 version
        winmm shlwapi imm32 setupapi bcrypt ntdll'''.split())
    for path in (sdk / 'lib').glob('lib*.a'):
        if path.name[3:-2] not in imports:
            remove(path)
    for path in (sdk / 'bin').glob('*.exe'):
        if path.stem.lower() not in tools:
            remove(path)
    for path in (sdk / 'lib/gcc').glob('*/*/*'):
        if path.name in {'cc1.exe', 'lto1.exe', 'g++-mapper-server.exe', 'plugin'}:
            remove(path)
    for path in (sdk / 'share').iterdir():
        if not path.name.startswith(('cmake', 'licenses')):
            remove(path)
    # Keep DLLs used by the compiler and build tools, including imports of
    # other DLLs. Leave FFmpeg, SDL, launcher and ISO helper trees independent.
    dlls = {p.name.lower(): p for p in (sdk / 'bin').glob('*.dll')}
    pending = [*sdk.glob('bin/*.exe'), *sdk.glob('lib/gcc/*/*/*.exe'),
               *sdk.glob('lib/gcc/*/*/*.dll'), *sdk.glob('*/bin/*.exe')]
    while pending:
        dump = subprocess.check_output(['x86_64-w64-mingw32-objdump', '-p',
                                        pending.pop()], text=True, errors='replace')
        for name in re.findall(r'DLL Name:\s*([^\r\n]+)', dump):
            dep = dlls.pop(name.strip().lower(), None)
            if dep:
                pending.append(dep)
    for path in dlls.values():
        remove(path)


if __name__ == '__main__':
    stage = Path(sys.argv[1]).resolve()
    sdk = stage / '.support/sdk'
    if not (stage / 'recomplauncher.json').is_file() or not (stage / 'SDK-SOURCES.txt').is_file():
        raise SystemExit('Expected a clean release staging directory')
    if sdk.is_symlink() or not sdk.resolve().is_relative_to(stage) or any(
            (stage / '.support' / name).exists() for name in ('rengoku', 'rengoku.exe', 'states')):
        raise SystemExit('Refusing to trim an installed game or external SDK')
    if (stage / 'Rengoku Launcher.exe').is_file():
        windows(sdk)
    elif (stage / 'Rengoku Launcher').is_file():
        linux(stage, sdk)
    else:
        raise SystemExit('No launcher in stage')
