"""MSYS2 UCRT64 PE dependency closure and fail-closed release payload audit."""
import hashlib,json,os,re,shutil,subprocess,sys
from pathlib import Path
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
def posix(p): return command('cygpath','-u',str(p))
if mode=='copy':
    index={}
    for p in prefix.rglob('*.dll'): index.setdefault(p.name.lower(),[]).append(p)
    # windeployqt deploys qwindows only; the isolated CLI smoke needs qoffscreen.
    offscreen=index.get('qoffscreen.dll',[])
    if not offscreen: raise RuntimeError('Official Qt offscreen platform plugin missing')
    (stage/'platforms').mkdir(exist_ok=True)
    shutil.copy2(offscreen[0],stage/'platforms/qoffscreen.dll')
    (stage/'qt.conf').write_bytes(b'[Paths]\nPrefix=.\nPlugins=.\n')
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
    owners={};local_binaries={}
    for p in sorted(stage.rglob('*')):
        if p.suffix.lower() not in ('.exe','.dll'): continue
        # Original application/bridge and pinned standalone renderer are not MSYS2 packages.
        if p.name.lower() in ('kriv-qt.exe','kriv-planegcs.dll','libkriv-planegcs.dll','cycles.exe'): continue
        if p.name.lower()=='libkriv_krita_triangle.dll':
            build=Path(os.environ['KRIV_WINDOWS_APP_BUILD'])
            source=Path(os.environ['KRIV_WINDOWS_SOURCE_ROOT'])
            # qt_standard_project_setup() places Windows runtime targets at the build root.
            original=build/p.name
            if not original.is_file():
                raise RuntimeError(f'Local Krita CMake target artifact is missing: {original}')
            if digest(p)!=digest(original):
                raise RuntimeError(f'Local Krita DLL hash mismatch: {p}; built={digest(original)} staged={digest(p)}')
            inputs=['KoTriangleColorSelector.cpp','KoTriangleColorSelector.h','CMakeLists.txt','LICENSE','NOTICE.md']
            for name in inputs:
                copied=stage/'sources/krita-triangle'/name
                upstream=source/'qt/third_party/krita_triangle'/name
                if not copied.is_file() or digest(copied)!=digest(upstream):
                    raise RuntimeError(f'Local Krita corresponding source is missing or changed: {name}')
            license=stage/'licenses/krita-triangle/LICENSE'
            if not license.is_file() or digest(license)!=digest(source/'qt/third_party/krita_triangle/LICENSE'):
                raise RuntimeError('Local Krita DLL license missing or changed')
            local_binaries[p.relative_to(stage).as_posix()]={'target':'kriv_krita_triangle',
                'sha256':digest(p),'build_artifact':str(original),'source_revision':(stage/'REVISION.txt').read_text().strip(),
                'sources':['sources/krita-triangle/'+name for name in inputs],
                'license':'licenses/krita-triangle/LICENSE','origin':'current CMake target; bundled LGPL-2.1-or-later adapter'}
            continue
        matches=[v for v in index.get(p.name.lower(),[]) if digest(v)==digest(p)]
        if not matches: raise RuntimeError(f'No official UCRT64 binary provenance for {p}')
        owners[p.relative_to(stage).as_posix()]={'source':posix(matches[0]),'package':command('pacman','-Qoq',posix(matches[0])),'sha256':digest(p)}
    manifest.write_text(json.dumps({'binaries':records,'owners':owners,'local_binaries':local_binaries},indent=2)+'\n',encoding='utf-8')
elif mode=='notices':
    data=json.loads(manifest.read_text(encoding='utf-8'))
    for package in sorted({r['package'] for r in data['owners'].values()}):
        target=stage/'licenses/windows'/package;target.mkdir(parents=True,exist_ok=True)
        (target/'PACKAGE.txt').write_text(command('pacman','-Qi',package)+'\n',encoding='utf-8')
        files=command('pacman','-Qlq',package).splitlines();count=0
        for file in files:
            if '/share/licenses/' not in file: continue
            source=Path(command('cygpath','-am',file))
            if not source.is_file(): continue
            destination=target/file.split('/share/licenses/',1)[1]
            destination.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,destination);count+=1
        if not count: raise RuntimeError(f'No packaged license notices found for {package}')
elif mode=='audit':
    data=json.loads(manifest.read_text(encoding='utf-8'))
    for p in [*stage.rglob('*.dll'),*stage.rglob('*.exe')]:
        directory=stage/'render' if p.is_relative_to(stage/'render') else stage
        names={v.name.lower() for v in directory.glob('*.dll')}|{v.name.lower() for v in p.parent.glob('*.dll')}
        for name in imports(p):
            if name.lower() not in names and not name.lower().startswith(('api-ms-win-','ext-ms-win-')) and not (system/name).is_file():
                raise RuntimeError(f'Unresolved packaged import {name}')
        if p.name.lower()=='msys-2.0.dll': raise RuntimeError('MSYS runtime must not be bundled')
    required=['kriv-qt.exe','render/cycles.exe','platforms/qwindows.dll','platforms/qoffscreen.dll','qt.conf','REVISION.txt','LICENSE','THIRD_PARTY_NOTICES.md','licenses/windows/Cycles-Apache-2.0.txt','sources/planegcs/COPYING.LIB','living-room.kriv','measured-room.kriv']
    for name in required:
        if not (stage/name).is_file(): raise RuntimeError(f'Required payload file missing: {name}')
    for path,record in data.get('local_binaries',{}).items():
        if digest(stage/path)!=record['sha256']: raise RuntimeError('Local binary provenance hash changed')
        if not all((stage/name).is_file() for name in record['sources']+[record['license']]):
            raise RuntimeError('Missing local binary sources/license')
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
