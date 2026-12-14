#!/usr/bin/env python3
"""Assemble a local Rengoku builder from a private workspace on CachyOS x86_64."""
from pathlib import Path
import argparse, tempfile, os, shutil, subprocess, tarfile, time
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('workspace', type=Path, help='Private port workspace with the complete build inputs')
parser.add_argument('--launcher', required=True, type=Path, help='Path to the compiled Qt launcher')
args = parser.parse_args()
ROOT = args.workspace.resolve()
launcher = args.launcher.resolve()
for relative in ('generated/rengoku/project.toml', 'generated/rengoku/runtime/CMakeLists.txt',
                 'toolchain/psprism/Makefile', 'toolchain/pspdecrypt/pspdecrypt'):
 if not (ROOT / relative).is_file():
  parser.error(f'Private workspace is missing {relative}')
if not launcher.is_file() or not os.access(launcher, os.X_OK):
 parser.error('--launcher must point to a built executable')
OUT=ROOT/'dist'; OUT.mkdir(exist_ok=True)
scratch=tempfile.TemporaryDirectory(prefix='rengoku-builder-')
stage=Path(scratch.name)
exclude={'.git','build','dist','disc','original','.psprecomp','.refract','.runtime','refract','states','logs','ms0','__pycache__','.pid','ENV VALUES.md'}
for rel in ('LICENSE','generated/rengoku','toolchain/psprism','toolchain/pspdecrypt'):
 src=ROOT/rel
 if not src.exists(): continue
 dst=stage/('.support/game' if rel=='generated/rengoku' else '.support/toolchain/psprism' if rel=='toolchain/psprism' else '.support/toolchain/pspdecrypt' if rel=='toolchain/pspdecrypt' else rel)
 if src.is_dir():
  for item in src.rglob('*'):
   if not item.is_file(): continue
   parts=item.relative_to(src).parts
   if any(x in exclude for x in parts): continue
   if rel=='generated/rengoku' and (parts[:2]==('src','generated') or parts[0] in {'disc','original'}): continue
   if item.name=='pspdecrypt' or (parts != ('tools','sentinel.png') and item.suffix.lower() in {'.o','.a','.iso','.rgs','.prx','.pbp','.elf','.bin','.png','.jpg','.jpeg','.wav','.mp3','.mp4','.m4v'}): continue
   target=dst/item.relative_to(src); target.parent.mkdir(parents=True,exist_ok=True); shutil.copy2(item,target,follow_symlinks=False)
 else:
  dst.parent.mkdir(parents=True,exist_ok=True); shutil.copy2(src,dst)

# Carry the installed build stack under .support/sdk. This targets CachyOS x86_64.
required=['gcc','cmake','ninja','qt6-base','sdl2-compat','ffmpeg','xxhash','openssl','zlib','pkgconf','binutils']
if not shutil.which('pactree'): raise SystemExit('pactree is required to collect the self-contained SDK')
packages=set()
for pkg in required:
 r=subprocess.run(['pactree','-u',pkg],text=True,capture_output=True)
 if r.returncode: raise SystemExit(f'Cannot resolve installed SDK package {pkg}: {r.stderr}')
 packages.update(r.stdout.split())
listing=subprocess.run(['pacman','-Qlq',*sorted(packages)],text=True,capture_output=True,check=True)
sdk=stage/'.support/sdk'; selected=set()
roots=('/usr/bin/','/usr/include/','/usr/lib/','/usr/share/cmake/','/usr/share/qt6/','/usr/share/pkgconfig/','/usr/share/licenses/','/usr/share/glib-2.0/schemas/')
for raw in listing.stdout.splitlines():
 if not raw.startswith(roots) or any(x in raw for x in ('/man/','/locale/','/doc/','/examples/','/gtk-doc/')): continue
 if os.path.islink(raw) or (os.path.isfile(raw) and os.access(raw,os.R_OK)): selected.add(raw)
for raw in sorted(selected):
 src=Path(raw); dst=sdk/raw.lstrip('/'); dst.parent.mkdir(parents=True,exist_ok=True)
 if src.is_symlink():
  link=os.readlink(src)
  if link.startswith('/usr/') and link in selected: link=os.path.relpath(sdk/link.lstrip('/'),dst.parent)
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
subprocess.run(['make','-C',str(ROOT/'toolchain/psprism'),'psprism','-j4'],check=True)
bin_dir=stage/'.support/bin'; bin_dir.mkdir(parents=True,exist_ok=True); shutil.copy2(launcher,stage/'Rengoku Launcher')
psp=ROOT/'toolchain/pspdecrypt/pspdecrypt'
if not psp.is_file(): raise SystemExit('Build toolchain/pspdecrypt/pspdecrypt first')
shutil.copy2(psp,bin_dir/'pspdecrypt'); (bin_dir/'pspdecrypt').chmod(0o755)
psprism=ROOT/'toolchain/psprism/build/bin/psprism'
if not psprism.is_file(): raise SystemExit('Build toolchain/psprism/build/bin/psprism first')
shutil.copy2(psprism,bin_dir/'psprism'); (bin_dir/'psprism').chmod(0o755)
prebuilt=stage/'.support/prebuilt'; prebuilt.mkdir(parents=True,exist_ok=True)
runtime_build=stage/'.support/runtime-build'
subprocess.run([str(sdk/'usr/bin/cmake'),'-S',str(stage/'.support/game/runtime'),'-B',str(runtime_build),'-G','Ninja','-DCMAKE_BUILD_TYPE=Release','-DRGL_DESKTOP_DIALOGS=OFF'],env=sdk_env,check=True)
subprocess.run([str(sdk/'usr/bin/cmake'),'--build',str(runtime_build),'--target','RengokuRuntime','-j12'],env=sdk_env,check=True)
for lib in ('libRengokuRuntime.a','librengoku_atrac.a'):
 shutil.copy2(runtime_build/lib,prebuilt/lib)
shutil.rmtree(runtime_build)
project=stage/'.support/game/project.toml'
if project.exists(): project.write_text(chr(10).join(x for x in project.read_text().splitlines() if not x.startswith(('input_sha256 =','executable_sha256 =')))+chr(10))
(stage/'README.txt').write_text('''Rengoku Launcher

1. Extract this folder and run Rengoku Launcher.
2. Select your Rengoku ISO and click Build once.
3. The built game appears beside the launcher as ./rengoku.
4. Click Run for later sessions; rebuild only after changing the ISO or source.

The hidden .support folder contains the native build SDK, prebuilt runtime libraries, PSPrism, game source, and standalone PSP decryption tool. Build creates ./rengoku from your ISO. This archive was built from a private workspace for local use.
''')
(stage/'BUILD-REQUIREMENTS.txt').write_text('''Build tools and libraries are bundled for CachyOS x86_64; no compiler, CMake,
Qt development kit, SDL development kit, FFmpeg development kit, or package
installation is required. Qt, SDL, and FFmpeg runtime libraries remain bundled
for the launcher and game. FMV decoding remains enabled. The host
still needs a Linux graphical session and working OpenGL/Mesa or vendor GPU
drivers. PPSSPP is not required. pspdecrypt licensing and source are included
under .support/toolchain/pspdecrypt.
''')
archive=OUT/('rengoku-builder-linux-'+time.strftime('%Y%m%d')+'.tar.gz')
stage.chmod(0o755)
with tarfile.open(archive.with_suffix('.partial'),'w:gz',compresslevel=6) as tf: tf.add(stage,arcname='Rengoku-Launcher')
archive.with_suffix('.partial').replace(archive)
print(archive)
scratch.cleanup()
