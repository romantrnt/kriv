"""MSYS2 UCRT64 PE dependency closure and fail-closed release payload audit."""
import hashlib,json,os,re,shutil,subprocess,sys
sys.dont_write_bytecode=True
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/"tools"/"qa"))
from windows_sources import include as include_sources
mode='copy'
args=sys.argv[1:]
if args and args[0].startswith('--'):
    mode=args.pop(0)[2:]
if len(args)!=2: raise SystemExit('runtime_deps.py [--notices|--audit] STAGE UCRT64_PREFIX')
stage,prefix=map(Path,args)
objdump=prefix/'bin/objdump.exe'
system=Path(os.environ.get('SystemRoot','C:/Windows'))/'System32'
manifest=stage/'DLLS.json'
def digest(p): return hashlib.sha256(p.read_bytes()).hexdigest()
def imports(p):
    data=subprocess.check_output([str(objdump),'-p',str(p)],text=True,errors='replace')
    if 'pei-x86-64' not in data: raise RuntimeError(f'Not a Windows x64 PE: {p}')
    return re.findall(r'DLL Name:\s*(\S+)',data)
def command(*a): return subprocess.check_output(a,text=True,errors='strict').strip()
def posix(p):
    return '/ucrt64/'+p.relative_to(prefix).as_posix()
def corresponding_sources():
    # Keep both DLLs replaceable. Check the actual distributed files, including
    # the license copy, against this checkout rather than just testing existence.
    checkout=Path(__file__).resolve().parents[1]/'third_party'
    result={}
    for directory,installed,license_file in (
        ('krita_triangle','krita-triangle','LICENSE'),
        ('krita_popup','krita-popup','LICENSE'),
        ('planegcs','planegcs','COPYING.LIB'),
    ):
        origin=checkout/directory
        copies={'licenses/'+installed+'/'+license_file:origin/license_file}
        for source in sorted(origin.rglob('*')):
            if source.is_file():
                copies['sources/'+installed+'/'+source.relative_to(origin).as_posix()]=source
        for name,source in copies.items():
            if not (stage/name).is_file() or digest(stage/name)!=digest(source):
                raise RuntimeError('Local adapter source or license missing or changed: '+name)
            result[name]=digest(source)
    return result

def ffmpeg_sources(target,package):
    # The MSYS2 9.1-2 package ships DLLs without /share/licenses.
    # Match both the exact binary package and the verified packaging sources.
    version=command('pacman','-Q',package).split()[-1]
    if version!='9.1-2':
        raise RuntimeError('Review MSYS2 FFmpeg source hashes for '+version)
    src=stage/'sources'/'ffmpeg-9.1-2'
    src.mkdir(parents=True,exist_ok=True)
    inputs={
        'ffmpeg-9.1.tar.xz':'1a4d394ae63d190a526cd052eb4415c156b5c5e2df37efab41a7de0b8fde2433',
        'pathtools.c':'ebf471173f5ee9c4416c10a78760cea8afaf1a4a6e653977321e8547ce7bf3c0',
        'pathtools.h':'1585ef1b61cf53a2ca27049c11d49e0834683dfda798f03547761375df482a90',
        '0005-Win32-Add-path-relocation-to-frei0r-plugins-search.patch':'8c74e9b5800dbb41c33a60114712726ec768ad6de8f147c2eb30656fd4c899cc',
        'PKGBUILD':'4be092dd59cdababfc3923fea27005183b3b6e3beb3aa07745f79fd438e7752d'
    }
    import tarfile
    upstream='https://raw.githubusercontent.com/msys2/MINGW-packages/ac2076b2e7084b67ba6db2558eb67ef81311cf1e/mingw-w64-ffmpeg/'
    for name,expected in inputs.items():
        dest=src/name
        url=('https://ffmpeg.org/releases/' if name.endswith('.xz') else upstream)+name
        subprocess.run(['curl','-fLsS','--retry','3',url,'-o',dest.as_posix()],check=True)
        if digest(dest)!=expected: raise RuntimeError('FFmpeg source hash mismatch: '+name)
    with tarfile.open(src/'ffmpeg-9.1.tar.xz') as archive:
        for name in ('COPYING.GPLv2','COPYING.GPLv3','COPYING.LGPLv2.1','COPYING.LGPLv3','LICENSE.md','CREDITS'):
            (target/name).write_bytes(archive.extractfile('ffmpeg-9.1/'+name).read())
    (target/'SOURCE.txt').write_text(upstream+'PKGBUILD\nBundled source and patches: sources/ffmpeg-9.1-2\nGPL-3.0-or-later (MSYS2 configuration)\n',encoding='utf-8')
if mode=='copy':
    index={}
    for p in prefix.rglob('*.dll'): index.setdefault(p.name.lower(),[]).append(p)
    records=[];queue=list(stage.rglob('*.dll'))+list(stage.rglob('*.exe'));seen=set()
    while queue:
        binary=queue.pop(0)
        if binary in seen: continue
        seen.add(binary)
        dlls=imports(binary);records.append({'path':binary.relative_to(stage).as_posix(),'imports':dlls})
        for name in dlls:
            if name.lower().startswith(('api-ms-win-','ext-ms-win-')): continue
            # Prefer the application/runtime-local file, then a UCRT64 dependency.
            directory=stage/'render' if binary.is_relative_to(stage/'render') else stage
            if (binary.parent/name).exists() or (directory/name).exists(): continue
            choices=index.get(name.lower(),[])
            if not choices:
                if (system/name).is_file(): continue
                raise RuntimeError(f'Unresolved dependency {name} from {binary}')
            chosen=next((p for p in choices if p.parent==prefix/'bin'),choices[0])
            destination=directory/name
            if destination.exists() and digest(destination)!=digest(chosen):
                raise RuntimeError(f'Conflicting DLL {name}')
            shutil.copy2(chosen,destination);queue.append(destination)
    # The three LGPL adapters are built by this checkout, not installed by pacman.
    # Require the exact bytes from the matching build target, at the kit root.
    build=Path(os.environ['KRIV_WINDOWS_BUILD'])
    targets={'kriv-qt.exe':build/'app/kriv-qt.exe',
             'kriv-update-helper.exe':build/'app/kriv-update-helper.exe',
             'render/cycles.exe':build/'cycles-install/cycles.exe'}
    for folder,stem in [('planegcs','kriv-planegcs'),('krita_triangle','kriv_krita_triangle'),('krita_popup','kriv_krita_popup')]:
        candidates=[name for name in (stem+'.dll','lib'+stem+'.dll') if (stage/name).is_file()]
        if len(candidates)!=1: raise RuntimeError(f'Expected exactly one {stem} adapter')
        name=candidates[0]
        paths=[build/'app'/name,build/'app/third_party'/folder/name]
        found=[p for p in paths if p.is_file()]
        if len(found)!=1: raise RuntimeError(f'Missing or ambiguous build output: {name}')
        targets[name]=found[0]
    built={}
    for rel,source in targets.items():
        if not source.is_file() or digest(source)!=digest(stage/rel):
            raise RuntimeError(f'Packaged component differs from build: {rel}')
        built[rel]=digest(source)
    owners={}
    for p in sorted(stage.rglob('*')):
        if p.suffix.lower() not in ('.exe','.dll'): continue
        # Original application/bridge and pinned standalone renderer are not MSYS2 packages.
        if p.relative_to(stage).as_posix() in built: continue
        matches=[v for v in index.get(p.name.lower(),[]) if digest(v)==digest(p)]
        if not matches: raise RuntimeError(f'No official UCRT64 binary provenance for {p}')
        owners[p.relative_to(stage).as_posix()]={'source':posix(matches[0]),'package':command('pacman','-Qoq',posix(matches[0])),'sha256':digest(p)}
    manifest.write_text(json.dumps({'binaries':records,'owners':owners,'built':built,
        'source_revision':(stage/'REVISION.txt').read_text().strip(),
        'corresponding_sources':corresponding_sources()},indent=2)+'\n',encoding='utf-8')
elif mode=='notices':
    data=json.loads(manifest.read_text(encoding='utf-8'))
    missing=[]
    for package in sorted({r['package'] for r in data['owners'].values()}):
        target=stage/'licenses/windows'/package;target.mkdir(parents=True,exist_ok=True)
        (target/'PACKAGE.txt').write_text(command('pacman','-Qi',package)+'\n',encoding='utf-8')
        files=command('pacman','-Qlq',package).splitlines();count=0
        for file in files:
            if '/share/licenses/' not in file: continue
            if not file.startswith('/ucrt64/'): raise RuntimeError('Unexpected notice path: '+file)
            source=prefix/file[len('/ucrt64/'):]
            if not source.is_file(): continue
            destination=target/file.split('/share/licenses/',1)[1]
            destination.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,destination);count+=1
        if package=='mingw-w64-ucrt-x86_64-ffmpeg':
            ffmpeg_sources(target,package)
        else:
            version=command('pacman','-Q',package).split()[-1]
            if not include_sources(stage,package,version,not count) and not count:
                missing.append(package)
    if missing: raise RuntimeError('Missing packaged license notices: '+', '.join(missing))
elif mode=='audit':
    data=json.loads(manifest.read_text(encoding='utf-8'))
    known={rel:entry['sha256'] for rel,entry in data['owners'].items()}
    known.update(data['built'])
    if data['source_revision']!=(stage/'REVISION.txt').read_text().strip() or data['corresponding_sources']!=corresponding_sources():
        raise RuntimeError('Local source provenance changed after staging')
    for rel,expected in known.items():
        if digest(stage/rel)!=expected: raise RuntimeError(f'Binary changed after staging: {rel}')
    for p in [*stage.rglob('*.dll'),*stage.rglob('*.exe')]:
        if p.relative_to(stage).as_posix() not in known: raise RuntimeError(f'Untracked binary: {p}')
        directory=stage/'render' if p.is_relative_to(stage/'render') else stage
        names={v.name.lower() for v in directory.glob('*.dll')}|{v.name.lower() for v in p.parent.glob('*.dll')}
        for name in imports(p):
            if name.lower() not in names and not name.lower().startswith(('api-ms-win-','ext-ms-win-')) and not (system/name).is_file():
                raise RuntimeError(f'Unresolved packaged import {name}')
        if p.name.lower()=='msys-2.0.dll': raise RuntimeError('MSYS runtime must not be bundled')
    required=['licenses/krita-popup/LICENSE','sources/krita-popup/kis_popup_palette.cpp','sources/krita-popup/kis_popup_palette.h','sources/krita-popup/CMakeLists.txt','sources/krita-popup/NOTICE.md','qt.conf','platforms/qoffscreen.dll','licenses/krita-icons/NOTICE.md','licenses/Tabler-MIT.txt','licenses/Tabler-SOURCES.md','kriv-qt.exe','kriv-update-helper.exe','render/cycles.exe','platforms/qwindows.dll','REVISION.txt','LICENSE','THIRD_PARTY_NOTICES.md','licenses/windows/Cycles-Apache-2.0.txt','sources/planegcs/COPYING.LIB','licenses/krita-triangle/LICENSE','sources/krita-triangle/KoTriangleColorSelector.cpp','sources/krita-triangle/KoTriangleColorSelector.h','sources/krita-triangle/CMakeLists.txt','sources/krita-triangle/NOTICE.md','living-room.kriv','measured-room.kriv']
    for name in required:
        if not (stage/name).is_file(): raise RuntimeError(f'Required payload file missing: {name}')
    for r in data['owners'].values():
        if not (stage/'licenses/windows'/r['package']/'PACKAGE.txt').is_file(): raise RuntimeError('Missing dependency notices')
    lines=[]
    for p in sorted(stage.rglob('*')):
        if not p.is_file(): continue
        rel=p.relative_to(stage).as_posix()
        if re.search(r'(?i)(studia_pics|hozy|avito|private-scenes|\.blend[0-9]?$|\.heic$|(^|/)(\.env|credentials|id_rsa)(/|$)|\.pem$|\.p12$)',rel): raise RuntimeError(f'Private/unexpected payload: {rel}')
        if rel!='SHA256SUMS': lines.append(digest(p)+'  '+rel)
    (stage/'SHA256SUMS').write_text('\n'.join(lines)+'\n',encoding='utf-8')
else: raise SystemExit('Unknown mode')
