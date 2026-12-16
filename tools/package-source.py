#!/usr/bin/env python3
"""Assemble a local Rengoku builder from the public source checkout on CachyOS x86_64."""
from pathlib import Path
import argparse, tempfile, os, shutil, subprocess, tarfile, time
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output', type=Path, help='Output .tar.gz file')
args = parser.parse_args()
ROOT = Path(__file__).resolve().parent.parent
build = ROOT / 'build'
prepared = build / 'Rengoku-Launcher'
archive = (args.output or ROOT / 'dist' /
           ('rengoku-linux-x86_64-' + time.strftime('%Y%m%d') + '.tar.gz')).resolve()
archive.parent.mkdir(parents=True, exist_ok=True)
subprocess.run([str(ROOT / 'tools/prepare-linux.sh')], check=True)

scratch = tempfile.TemporaryDirectory(prefix='rengoku-builder-')
stage = Path(scratch.name)
support = stage / '.support'
game = support / 'game'
(game / 'platform/linux').mkdir(parents=True)
for name in ('CMakeLists.txt', 'Makefile', 'project.toml', 'platform/linux/launch_options.hpp'):
    shutil.copy2(ROOT / 'game' / name, game / name)
for name in ('LICENSE', 'LICENSING.md', 'THIRD_PARTY_NOTICES.md', 'recomplauncher.json'):
    shutil.copy2(ROOT / name, stage / name)
shutil.copytree(prepared / '.support/bin', support / 'bin')
shutil.copytree(prepared / '.support/toolchain/psprism',
                support / 'toolchain/psprism')
shutil.copytree(support / 'toolchain/psprism/runtime', game / 'runtime')
shutil.copytree(support / 'toolchain/psprism/include', game / 'include')
shutil.copy2(prepared / 'Rengoku Launcher', stage / 'Rengoku Launcher')
decrypt_source = support / 'toolchain/pspdecrypt'
decrypt_source.mkdir()
with subprocess.Popen(['git', '-C', str(build / 'pspdecrypt'), 'archive', 'HEAD'],
                      stdout=subprocess.PIPE) as source:
    subprocess.run(['tar', '-x', '-C', str(decrypt_source)],
                   stdin=source.stdout, check=True)
    if source.wait():
        raise SystemExit('Could not archive the PSP decryptor source')

# Carry the installed build stack under .support/sdk. This targets CachyOS x86_64.
required=['gcc','cmake','ninja','qt6-base','sdl2-compat','ffmpeg','xxhash','openssl','zlib','pkgconf','binutils']
if not shutil.which('pactree'): raise SystemExit('pactree is required to collect the self-contained SDK')
packages=set()
for pkg in required:
 r=subprocess.run(['pactree','-u',pkg],text=True,capture_output=True)
 if r.returncode: raise SystemExit(f'Cannot resolve installed SDK package {pkg}: {r.stderr}')
 packages.update(r.stdout.split())
listing=subprocess.run(['pacman','-Qlq',*sorted(packages)],text=True,capture_output=True,check=True)
package_versions = subprocess.check_output(['pacman', '-Q', *sorted(packages)], text=True)
(stage / 'SDK-SOURCES.txt').write_text(
    'Installed CachyOS/Arch x86_64 packages used in this SDK.\n'
    'Build recipes: https://github.com/CachyOS/CachyOS-PKGBUILDS\n'
    'Arch package recipes: https://gitlab.archlinux.org/archlinux/packaging/packages\n'
    'License notices are in .support/sdk/usr/share/licenses.\n\n'
    + package_versions)

sdk=stage/'.support/sdk'; selected=set()
roots=('/usr/bin/','/usr/include/','/usr/lib/','/usr/share/cmake/','/usr/share/qt6/','/usr/share/pkgconfig/','/usr/share/licenses/','/usr/share/glib-2.0/schemas/')
for raw in listing.stdout.splitlines():
 if not raw.startswith(roots) or any(x in raw for x in ('/man/','/locale/','/doc/','/examples/','/gtk-doc/')): continue
 if os.path.islink(raw) or (os.path.isfile(raw) and os.access(raw,os.R_OK)): selected.add(raw)
for raw in sorted(selected):
 src=Path(raw); dst=sdk/raw.lstrip('/'); dst.parent.mkdir(parents=True,exist_ok=True)
 if src.is_symlink():
  link=os.readlink(src)
  if link.startswith('/usr/'):
   # License links may point at documentation excluded from the SDK.
   if link.startswith('/usr/share/doc/') and src.is_file():
    shutil.copy2(src,dst)
    continue
   link=os.path.relpath(sdk/link.lstrip('/'),dst.parent)
  if dst.exists() or dst.is_symlink(): dst.unlink()
  dst.symlink_to(link)
 else: shutil.copy2(src,dst)
# The game build consumes bundled static runtime libraries and a prebuilt Qt
# launcher, so these development payloads and unrelated helper runtimes are not
# needed by end users.
for relative in (
    "usr/lib/python3.14", "usr/lib/guile", "usr/lib/glycin-loaders",
    "usr/include/qt6", "usr/lib/cmake/Qt6", "usr/lib/cmake/Qt6CoreTools",
    "usr/lib/cmake/Qt6GuiTools", "usr/lib/cmake/Qt6WidgetsTools",
    "usr/share/qt6/translations",
):
 path=sdk/relative
 if path.is_dir(): shutil.rmtree(path)
 elif path.exists() or path.is_symlink(): path.unlink()
# Keep only the C++ compiler frontend used by the game project. This package
# builds C++ only; the C frontend, 32-bit multilib, LTO frontend and GCC plugin
# development headers are not needed.
compiler=shutil.which('g++'); triple=subprocess.check_output([compiler,'-dumpmachine'],text=True).strip(); cc1=Path(subprocess.check_output([compiler,'-print-file-name=cc1plus'],text=True).strip()); version=cc1.parent.name
gcc_libdir=sdk/'usr/lib/gcc'/triple/version
for path in (gcc_libdir/'cc1',gcc_libdir/'lto1',gcc_libdir/'32',gcc_libdir/'plugin/include',sdk/'usr/include/python3.14'):
 if path.is_dir(): shutil.rmtree(path)
 elif path.exists() or path.is_symlink(): path.unlink()
# CTest, CPack, GUI configuration tools, codec command-line programs and
# transitive package utilities are not used by the launcher build workflow.
needed_bins={'g++','c++','as','ld','ld.bfd','ar','ranlib','nm',
 'objcopy','objdump','strip','readelf','addr2line','size','strings','elfedit',
 'cmake','ninja','pkgconf','pkg-config'}
for path in (sdk/'usr/bin').iterdir():
 if path.name not in needed_bins and (path.is_file() or path.is_symlink()):
  path.unlink()
wrapper_dir=sdk/'bin'; wrapper_dir.mkdir(parents=True,exist_ok=True)
wrapper=f'''#!/bin/sh
SDK_ROOT="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
export GCC_EXEC_PREFIX="$SDK_ROOT/usr/lib/gcc/"
export COMPILER_PATH="$SDK_ROOT/usr/lib/gcc/{triple}/{version}:$SDK_ROOT/usr/bin"
export C_INCLUDE_PATH="$SDK_ROOT/usr/include"
export CPLUS_INCLUDE_PATH="$SDK_ROOT/usr/include/c++/{version}:$SDK_ROOT/usr/include/c++/{version}/{triple}:$SDK_ROOT/usr/include/c++/{version}/backward:$SDK_ROOT/usr/include"
export LIBRARY_PATH="$SDK_ROOT/usr/lib/gcc/{triple}/{version}:$SDK_ROOT/usr/lib"
exec "$SDK_ROOT/usr/bin/g++" "$@"
'''
for name in ('g++','c++'):
 f=wrapper_dir/name; f.write_text(wrapper); f.chmod(0o755)

sdk_env=os.environ.copy()
sdk_env['PATH']=str(wrapper_dir)+':'+str(sdk/'usr/bin')+':'+sdk_env.get('PATH','')
sdk_env['LD_LIBRARY_PATH']=str(sdk/'usr/lib')+(':'+sdk_env['LD_LIBRARY_PATH'] if sdk_env.get('LD_LIBRARY_PATH') else '')
sdk_env['CXX']=str(wrapper_dir/'g++')
sdk_env['PKG_CONFIG_PATH']=str(sdk/'usr/lib/pkgconfig')+':'+str(sdk/'usr/share/pkgconfig')
sdk_env['PKG_CONFIG_LIBDIR']=sdk_env['PKG_CONFIG_PATH']
sdk_env['PKG_CONFIG_SYSROOT_DIR']=str(sdk)
sdk_env['CMAKE_PREFIX_PATH']=str(sdk/'usr')
sdk_env['CMAKE_INCLUDE_PATH']=str(sdk/'usr/include')
sdk_env['CMAKE_LIBRARY_PATH']=str(sdk/'usr/lib')
prebuilt=stage/'.support/prebuilt'; prebuilt.mkdir(parents=True,exist_ok=True)
runtime_build=stage/'.support/runtime-build'
subprocess.run([str(sdk/'usr/bin/cmake'),'-S',str(stage/'.support/game/runtime'),'-B',str(runtime_build),'-G','Ninja','-DCMAKE_BUILD_TYPE=Release','-DRGL_DESKTOP_DIALOGS=OFF'],env=sdk_env,check=True)
subprocess.run([str(sdk/'usr/bin/cmake'),'--build',str(runtime_build),'--target','RengokuRuntime','-j12'],env=sdk_env,check=True)
for lib in ('libRengokuRuntime.a','librengoku_atrac.a'):
 shutil.copy2(runtime_build/lib,prebuilt/lib)
shutil.rmtree(runtime_build)
(stage/'README.txt').write_text('''Rengoku Launcher

1. Extract this folder and run Rengoku Launcher.
2. Select your Rengoku ISO and click Build once.
3. The executable and its data files are stored in .support/.
4. Click Run for later sessions; rebuild only after changing the ISO or source.

The hidden .support folder contains the native build SDK, prebuilt runtime libraries, PSPrism, game source, and standalone PSP decryption tool. Build creates .support/rengoku from your ISO. The ISO is supplied by the player.
''')
(stage/'BUILD-REQUIREMENTS.txt').write_text('''Build tools and libraries are bundled for CachyOS x86_64; no compiler, CMake,
Qt development kit, SDL development kit, FFmpeg development kit, or package
installation is required. Qt, SDL, and FFmpeg runtime libraries remain bundled
for the launcher and game. FMV decoding remains enabled. The host
still needs a Linux graphical session and working OpenGL/Mesa or vendor GPU
drivers. PPSSPP is not required. pspdecrypt licensing and source are included
under .support/toolchain/pspdecrypt.
''')
# Drop links to pruned SDK components. Never depend on the host filesystem.
for path in sdk.rglob('*'):
 if path.is_symlink():
  if not path.resolve().is_relative_to(sdk):
   raise ValueError(f'SDK link escapes package: {path}')
  if not path.exists(): path.unlink()
stage.chmod(0o755)
subprocess.run(['python3', str(ROOT/'tools/check-release.py'), str(stage)], check=True)
with tarfile.open(archive.with_suffix('.partial'),'w:gz',compresslevel=6) as tf: tf.add(stage,arcname='Rengoku-Launcher')
archive.with_suffix('.partial').replace(archive)
print(archive)
scratch.cleanup()
