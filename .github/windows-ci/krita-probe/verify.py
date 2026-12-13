"""One native Windows provenance check, not an application or GUI acceptance test."""
import hashlib,json,os,shutil,subprocess,sys
from pathlib import Path
build,stage,prefix,helper=map(Path,sys.argv[1:])
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()
target=Path((build/'krita-target.txt').read_text().strip())
installed=stage/target.name
record={'scope':'Actual frozen LGPL component; CMake install and windeployqt, no full application/runtime claim',
        'source_sha':(stage/'REVISION.txt').read_text().strip(),'cmake_target':str(target),
        'expected_build_root_target':str(build/target.name),'built_sha256':digest(target),
        'installed_sha256':digest(installed),'installed_bytes':installed.stat().st_size}
assert target.resolve()==(build/target.name).resolve(),'CMake artifact is not at the expected root'
assert record['built_sha256']==record['installed_sha256'],'CMake install changed DLL bytes'
deploy=shutil.which('windeployqt6') or shutil.which('windeployqt')
subprocess.check_call([deploy,'--release','--no-translations','--no-compiler-runtime',str(stage/'dependency-probe.exe')])
record['deployed_sha256']=digest(installed)
record['strip_observed']=record['deployed_sha256']!=record['built_sha256']
(stage/'dependency-probe.exe').unlink() # Do not confuse this fixture with a kriv application.
output=stage/'Krita-DLL-PROVENANCE-CHECK.json'
output.write_text(json.dumps(record,indent=2)+'\n')
assert not record['strip_observed'],'windeployqt changed the component DLL bytes'
subprocess.check_call([sys.executable,str(helper),str(stage),str(prefix)])
data=json.loads((stage/'DLLS.json').read_text())
assert data['local_binaries'][target.name]['sha256']==record['built_sha256']
record['production_helper_accepts_real_target']=True
# Modify an unused DOS-header byte; the PE/import table stays valid. The real helper
# must reject the different hash rather than silently blessing a local-name allowlist.
original=installed.read_bytes();changed=bytearray(original);changed[0x20]^=1
installed.write_bytes(changed)
try:
    result=subprocess.run([sys.executable,str(helper),str(stage),str(prefix)],capture_output=True,text=True)
    assert result.returncode!=0 and 'Local Krita DLL hash mismatch' in result.stderr,result.stderr
    record['different_binary_rejected']=True
finally:
    installed.write_bytes(original)
record['passed']=True
output.write_text(json.dumps(record,indent=2)+'\n')
print(json.dumps(record,indent=2))
