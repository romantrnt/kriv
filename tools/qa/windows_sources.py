"""Verify original MSYS2 source archives for the Windows kit. Never execute a recipe."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import tempfile

LOCK = json.loads(Path(__file__).with_name('windows_sources.json').read_text())
PREFIX = 'mingw-w64-ucrt-x86_64-'
LEGAL = re.compile(r'^(?:copyright|copying|licen[sc]e|notice|authors|patents|contributors|unlicense)(?:[._-].*)?$',re.I)

def sha(path):
    with path.open('rb') as source:
        return hashlib.file_digest(source, 'sha256').hexdigest()

def fetch(filename, expected, folder):
    folder.mkdir(exist_ok=True, parents=True)
    path = folder/filename
    if path.exists() and sha(path)==expected:
        return path
    for host in ['repo.msys2.org', 'mirror.msys2.org']:
        url = 'https://' + host + '/mingw/sources/' + filename
        if subprocess.run(['curl','--proto','=https','-fLsS','--retry','2','--max-time','180',
                           url,'-o',filename],cwd=folder).returncode==0 and sha(path)==expected:
            return path
    raise RuntimeError('Unavailable or unexpected MSYS2 source: ' + filename)

def member(archive, name):
    return subprocess.check_output(['bsdtar','-xOf',archive.name,name],cwd=archive.parent)

def git_notices(archive,base,files):
    # Import objects into a fresh repository. No checkout, hooks or archive config.
    with tempfile.TemporaryDirectory() as repo:
        subprocess.run(['git','init','--bare','--quiet'],cwd=repo,check=True)
        for item in files:
            if item.endswith('.pack'):
                subprocess.run(['git','index-pack','--stdin'],input=member(archive,item),cwd=repo,check=True)
        if base=='x264':
            rev='b35605ace3ddf7c1a5d67a2eb553f034aef41d55'
        else:
            refs=member(archive,next(f for f in files if f.endswith('/packed-refs'))).decode()
            rev=re.search(r'^([a-f0-9]{40}) refs/tags/v2\.6$',refs,re.M)[1]
        names=subprocess.check_output(['git','ls-tree','-r','--name-only',rev],cwd=repo,text=True)
        for name in names.splitlines():
            if LEGAL.fullmatch(Path(name).name):
                yield name,subprocess.check_output(['git','show',rev+':'+name],cwd=repo)

def notices(archive,base):
    files=subprocess.check_output(['bsdtar','-tf',archive.name],cwd=archive.parent,text=True,encoding='utf-8',errors='replace').splitlines()
    if base in ('x264','rtmpdump'):
        yield from git_notices(archive,base,files)
        return
    for name in files:
        if not re.search(r'\.tar\.(gz|xz|bz2)$|\.tgz$',name):
            continue
        with tempfile.TemporaryFile() as payload:
            subprocess.run(['bsdtar','-xOf',archive.name,name],cwd=archive.parent,stdout=payload,check=True)
            payload.seek(0)
            with tarfile.open(fileobj=payload,mode='r|*') as upstream:
                for entry in upstream:
                    # JPEG XR 1.1 carries the original Microsoft BSD notice
                    # in its source headers. Preserve the entire header verbatim.
                    if base=='jxrlib' and entry.isfile() and Path(entry.name).name.lower()=='jxrglue.h':
                        data=upstream.extractfile(entry).read()
                        if all(term in data for term in (b'Microsoft',b'Redistribution and use',b'binary form',b'IN NO EVENT',b'POSSIBILITY OF SUCH DAMAGE')):
                            yield entry.name,data
                    if entry.isfile() and 0 < entry.size < 2000000 and LEGAL.fullmatch(Path(entry.name).name):
                        yield entry.name,upstream.extractfile(entry).read()

def include(stage, package, version, need_notices):
    name=package.removeprefix(PREFIX)
    if name not in LOCK:
        return False
    exact,base,expected=LOCK[name]
    if exact!=version:
        raise RuntimeError('Review source version for '+package+' '+version)
    filename='mingw-w64-'+base+'-'+exact+'.src.tar.zst'
    archive=fetch(filename,expected,stage/'sources'/'windows-runtime')
    target=stage/'licenses'/'windows'/package
    target.mkdir(parents=True,exist_ok=True)
    info={'source':'https://repo.msys2.org/mingw/sources/'+filename,'sha256':expected,
          'version':version,'package':package,'notices':{}}
    if need_notices:
        for original,data in notices(archive,base):
            dest='notice-%03d.txt'%len(info['notices'])
            (target/dest).write_bytes(data)
            info['notices'][dest]=original
        if not any(not Path(n).name.lower().startswith(('authors','contributors','patents'))
                   for n in info['notices'].values()):
            raise RuntimeError('Missing license text for '+package)
    (target/'SOURCE.json').write_text(json.dumps(info,indent=2)+'\n',encoding='utf-8')
    print('SOURCE',filename,len(info['notices']),flush=True)
    return True

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as temp:
        failures=[]
        for package,(version,base,_) in LOCK.items():
            try:
                include(Path(temp),PREFIX+package,version,base not in ('gcc','winpthreads','qt6-base','qt6-svg'))
            except Exception as exc:
                print('FAILED',package,repr(exc),flush=True)
                failures.append(package)
        if failures:
            sys.exit('Failed packages: '+', '.join(failures))
