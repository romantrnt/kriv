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
    # The two LGPL adapters are built by this checkout, not installed by pacman.
    # Require the exact bytes from the matching build target, at the kit root.
    build=Path(os.environ['KRIV_WINDOWS_BUILD'])
    targets={'kriv-qt.exe':build/'app/kriv-qt.exe',
             'render/cycles.exe':build/'cycles-install/cycles.exe'}
    for folder,stem in [('planegcs','kriv-planegcs'),('krita_triangle','kriv_krita_triangle')]:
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
    manifest.write_text(json.dumps({'binaries':records,'owners':owners,'built':built},indent=2)+'\n',encoding='utf-8')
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
    known={rel:entry['sha256'] for rel,entry in data['owners'].items()}
    known.update(data['built'])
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
    required=['kriv-qt.exe','render/cycles.exe','platforms/qwindows.dll','REVISION.txt','LICENSE','THIRD_PARTY_NOTICES.md','licenses/windows/Cycles-Apache-2.0.txt','sources/planegcs/COPYING.LIB','licenses/krita-triangle/LICENSE','sources/krita-triangle/KoTriangleColorSelector.cpp','sources/krita-triangle/KoTriangleColorSelector.h','sources/krita-triangle/CMakeLists.txt','sources/krita-triangle/NOTICE.md','living-room.kriv','measured-room.kriv']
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
