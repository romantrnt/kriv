#!/usr/bin/env python3
"""Make a relocatable local Linux candidate from the validated Qt install/template.
Only public tracked sources and the public CMake install are included.
"""
import argparse, hashlib, json, os, re, shutil, subprocess
from pathlib import Path

def run(args, **kw):
    return subprocess.check_output([str(x) for x in args], text=True, **kw)
def sha(path):
    digest=hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda:stream.read(1024*1024),b''):
            digest.update(chunk)
    return digest.hexdigest()

# The GCC Runtime Library Exception covers the application. Obtain the
# standalone shared runtimes from Arch instead of redistributing them.
host_gcc=('libgcc_s.so*','libstdc++.so*','libgomp.so*')
ignore_gcc=shutil.ignore_patterns(*host_gcc)

ap=argparse.ArgumentParser()
ap.add_argument('build',type=Path)
ap.add_argument('output',type=Path)
ap.add_argument('--template',type=Path,required=True)
a=ap.parse_args();repo=Path(__file__).resolve().parent.parent
build=a.build.resolve();out=a.output.resolve();template=a.template.resolve()
if out.exists():raise SystemExit('Output must be a new directory; existing builds are protected')
if run(['git','status','--porcelain'],cwd=repo).strip():raise SystemExit('Commit the candidate before bundling')
revision=run(['git','rev-parse','HEAD'],cwd=repo).strip()
subprocess.run(['cmake','--install',str(build),'--prefix',str(out),'--strip'],check=True)
for folder in ['lib','render']:
    shutil.copytree(template/folder,out/folder,dirs_exist_ok=True,symlinks=False,ignore=ignore_gcc)
# Current shared libraries must match this source, not an older template.
for name,folder in [('libkriv-planegcs.so','planegcs'),('libkriv_krita_triangle.so','krita_triangle'),('libkriv_krita_popup.so','krita_popup')]:
    shutil.copy2(build/'third_party'/folder/name,out/'lib'/name)
for folder in ['licenses','sources']:
    shutil.copytree(template/folder,out/folder,dirs_exist_ok=True,symlinks=False)
# Preserve current LGPL sources; obsolete experimental GPL HUD is not shipped.
for folder in ['sources/krita-hud','licenses/krita-hud']:
    if (out/folder).exists():shutil.rmtree(out/folder)
for legacy in (out/'sources').glob('kriv-*.tar'):legacy.unlink()
shutil.copytree(repo/'qt/third_party/krita_triangle',out/'sources/krita-triangle',dirs_exist_ok=True)
for package in ['qt6-base','qt6-svg','qt6-wayland','qt6-imageformats']:
    notices=Path('/usr/share/licenses')/package
    if notices.is_dir():shutil.copytree(notices,out/'licenses'/package,dirs_exist_ok=True)
plugins=Path(run(['/usr/lib/qt6/bin/qtpaths','--query','QT_INSTALL_PLUGINS']).strip())
plugin_files={
    'platforms':['libqxcb.so','libqwayland.so','libqoffscreen.so'],
    'imageformats':['libqjpeg.so','libqwebp.so','libqsvg.so'],
}
for folder,names in plugin_files.items():
    dest=out/'plugins'/folder;dest.mkdir(parents=True,exist_ok=True)
    for name in names:
        if (plugins/folder/name).exists():shutil.copy2(plugins/folder/name,dest/name)
for folder in ['iconengines','xcbglintegrations','wayland-graphics-integration-client','wayland-decoration-client','wayland-shell-integration']:
    if (plugins/folder).exists():shutil.copytree(plugins/folder,out/'plugins'/folder,symlinks=False)
translations=Path(run(['/usr/lib/qt6/bin/qtpaths','--query','QT_INSTALL_TRANSLATIONS']).strip())
(out/'translations').mkdir(exist_ok=True)
if (translations/'qtbase_ru.qm').exists():shutil.copy2(translations/'qtbase_ru.qm',out/'translations/qtbase_ru.qm')
# Bundle dependency closure. libc/loader and the graphics driver remain host ABI.
exclude=re.compile(r'^(ld-linux|lib(c|m|pthread|dl|rt|util|resolv|GL|EGL|GLX|GLdispatch|OpenGL|drm|gbm|nvidia)[.-])')
env=dict(os.environ,LD_LIBRARY_PATH=str(out/'lib')+':'+str(out/'render/lib'))
files=[out/'kriv-qt',out/'render/cycles']+list((out/'plugins').rglob('*.so'))+list((out/'lib').glob('*.so*'))
seen=set();copied={}
while files:
    elf=files.pop()
    if elf in seen or not elf.is_file():continue
    seen.add(elf)
    result=subprocess.run(['ldd',str(elf)],env=env,text=True,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
    if 'not found' in result.stdout:raise SystemExit('Unresolved dependency: '+str(elf)+'\n'+result.stdout)
    for line in result.stdout.splitlines():
        match=re.match(r'\s*(\S+) => (/\S+) \(',line)
        if not match:continue
        name,path=match.groups()
        if exclude.match(name) or ignore_gcc('',[name]):continue
        dest=out/'lib'/name
        if not dest.exists():
            shutil.copy2(path,dest);copied[name]=sha(dest);files.append(dest)
(out/'qt.conf').write_text('[Paths]\nPrefix=.\nLibraries=lib\nPlugins=plugins\nTranslations=translations\n')
(out/'run.sh').write_text('''#!/bin/sh
set -eu
app="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
export LD_LIBRARY_PATH="$app/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$app/plugins"
exec "$app/kriv-qt" "$@"
''')
(out/'run.sh').chmod(0o755)
with (out/'sources'/('kriv-'+revision+'.tar')).open('wb') as f:
    subprocess.run(['git','archive',revision],cwd=repo,stdout=f,check=True)
# Replace inherited build-tree RPATHs in the artifact only. CMake performs the ELF edit.
elfs=[out/'kriv-qt',out/'render/cycles']+list((out/'lib').glob('*.so*'))+list((out/'render/lib').glob('*.so*'))+list((out/'plugins').rglob('*.so'))
patched=[]
for elf in elfs:
    tags=run(['readelf','-d',elf],stderr=subprocess.DEVNULL)
    for line in tags.splitlines():
        if ('RUNPATH' in line or 'RPATH' in line) and any(x in line for x in ['/home/','/mnt/']):
            old=re.search(r'\[(.*)\]',line).group(1)
            relative=os.path.relpath(out/'lib',elf.parent)
            local='$ORIGIN' if relative=='.' else '$ORIGIN/'+relative
            script=out/'.local-rpath.cmake'
            script.write_text('file(RPATH_CHANGE FILE [=['+str(elf)+']=] OLD_RPATH [=['+old+']=] NEW_RPATH [=['+local+']=])\n')
            subprocess.run(['cmake','-P',str(script)],check=True,stdout=subprocess.DEVNULL)
            script.unlink();patched.append(str(elf.relative_to(out)))
    updated=run(['readelf','-d',elf],stderr=subprocess.DEVNULL)
    if any(('RUNPATH' in line or 'RPATH' in line) and any(x in line for x in ['/home/','/mnt/']) for line in updated.splitlines()):
        raise SystemExit('Nonportable ELF search path remains: '+str(elf))
for name in copied:copied[name]=sha(out/'lib'/name)
(out/'LOCAL-BUILD.json').write_text(json.dumps({'revision':revision,'binarySHA256':sha(out/'kriv-qt'),'cyclesSHA256':sha(out/'render/cycles'),'hostGlibc':run(['getconf','GNU_LIBC_VERSION']).strip(),'bundledLibraries':copied,'localizedSearchPaths':patched,'privateDataIncluded':False},indent=2))
(out/'LOCAL-README.txt').write_text('''Run ./run.sh, optionally followed by a .kriv path. The built-in example is public.
OCCT, Qt libraries/plugins/translations and standalone Cycles are local to this directory.
No adjacent checkout or /mnt runtime is required. glibc, libglvnd, graphics drivers, libgcc, libstdc++ and libgomp come from Arch.
This is a local Linux x86_64 candidate built on the glibc baseline recorded in LOCAL-BUILD.json;
older distributions and physical Windows are not validated by this package.
Private apartments, HOZY catalogs and personal profiles are not included.
Keep private input files/profiles outside this artifact. No desktop shortcut is installed.
Source and per-component licenses are under sources/ and licenses/.
The Krita triangle and Popup Palette ring are separate LGPL libraries with source under sources/.
Palette swatches are original kriv code. The experimental GPL Krita HUD is excluded.
No private scene or game library is shipped. No publication performed.
''')
for pattern in host_gcc:
    if any(out.rglob(pattern)):raise SystemExit('Host runtime bundled: '+pattern)
if (out/'REVISION.txt').read_text().strip()!=revision or run([out/'run.sh','--revision'],env=dict(os.environ,QT_QPA_PLATFORM='offscreen',LD_LIBRARY_PATH='')).strip()!=revision:
    raise SystemExit('Reconfigure the build for the current Git revision before bundling')
index=out/'sources/DEPENDENCY-PACKAGES.json'
packages=json.loads(index.read_text())
for package in ('libgcc','libstdc++','libgomp'):packages.pop(package,None)
index.write_text(json.dumps(packages,indent=2)+'\n')
source_notes=out/'sources/README.txt'
notes=re.sub(r'kriv: the exact [a-f0-9]{40} Git archive','kriv: the exact '+revision+' Git archive',source_notes.read_text())
source_notes.write_text(re.sub(r'GCC runtime libraries use the GCC Runtime\s+Library Exception\.', 'The GCC runtime is supplied separately by Arch.',notes))
manifest=out/'PAYLOAD-SHA256.json'
checks={str(p.relative_to(out)):sha(p) for p in sorted(out.rglob('*')) if p.is_file() and p!=manifest}
manifest.write_text(json.dumps(checks,indent=2)+'\n')
print(json.dumps({'artifact':str(out),'revision':revision,'binarySHA256':sha(out/'kriv-qt')},indent=2))
