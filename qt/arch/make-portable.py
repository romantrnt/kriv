"""Prepare a personal Arch runtime without pacman installation or root."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()

def safe(base, relative):
    path = (base / relative).resolve()
    if not path.is_relative_to(base):
        raise SystemExit('Unsafe path: ' + relative)
    return path

def archive(directory, owner, entry):
    name = entry['filename']
    cached = safe(Path('/var/cache/pacman/pkg').resolve(), name)
    if cached.is_file() and sha(cached) == entry['sha256']:
        return cached
    if not args.download:
        raise SystemExit('Missing cached package: ' + name + '. Pass --download to fetch from Arch.')
    target = safe(directory, name)
    for url in ('https://geo.mirror.pkgbuild.com/' + entry['repo'] + '/os/x86_64/' + name,
                'https://archive.archlinux.org/packages/' + owner[0] + '/' + owner + '/' + name):
        if subprocess.run(['curl', '-fsSL', '--proto', '=https', '--retry', '2',
                           '--max-time', '180', '-o', target, url]).returncode == 0:
            if sha(target) == entry['sha256']:
                return target
    raise SystemExit('No verified archive for ' + name)

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('output', type=Path, help='new directory outside this extracted kit')
parser.add_argument('--download', action='store_true', help='allow HTTPS downloads of missing locked Arch packages')
args = parser.parse_args()
src = Path(__file__).resolve().parent
dst = args.output.resolve()
if dst.exists() or dst.is_relative_to(src):
    raise SystemExit('Choose a new directory outside this kit')
subprocess.run(['sha256sum', '--quiet', '-c', 'SHA256SUMS'], cwd=src, check=True)
packages = json.loads((src/'arch-runtime.json').read_text())
with tempfile.TemporaryDirectory(dir=dst.parent) as work:
    stage = Path(work)/'personal'
    shutil.copytree(src, stage)
    for owner, entry in packages.items():
        print(owner, entry['version'], flush=True)
        with tempfile.TemporaryDirectory(dir=work) as scratch:
            tmp = Path(scratch)
            pkg = archive(tmp, owner, entry)
            paths = sorted({f['path'] for f in entry['files']})
            for path in paths:
                safe(tmp, path)
            subprocess.run(['bsdtar', '-xf', pkg, '-C', tmp, '--', *paths], check=True)
            for f in entry['files']:
                origin = safe(tmp, f['path'])
                if sha(origin) != f['sha256']:
                    raise SystemExit('Library differs from the tested build: ' + f['path'])
                target = safe(stage, f['target'])
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(origin, target)
    (stage/'qt.conf').write_text('[Paths]\nPrefix=.\nPlugins=plugins\n')
    (stage/'make-portable.py').unlink()
    (stage/'START.txt').write_text('Personal Arch copy. Run ./run.sh. Keep this folder together.\n'
                                   'Uses host glibc, C++ runtime, OpenGL and desktop libraries.\n'
                                   'Do not redistribute this local copy. See arch-runtime.json for provenance.\n')
    with (stage/'SHA256SUMS').open('w') as sums:
        for path in sorted(stage.rglob('*')):
            if path.is_file() and path != stage/'SHA256SUMS':
                print(sha(path), ' ' + path.relative_to(stage).as_posix(), file=sums)
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen', LD_LIBRARY_PATH=str(stage/'lib'))
    for exe in (stage/'kriv-qt', stage/'render/cycles'):
        report = subprocess.check_output(['ldd', exe], env=env, text=True)
        if 'not found' in report:
            raise SystemExit(report)
    rev = subprocess.check_output([stage/'run.sh', '--revision'], env=env, text=True).strip()
    if rev != (stage/'REVISION.txt').read_text().strip():
        raise SystemExit('Unexpected build revision')
    stage.rename(dst)
print('Ready:', dst/'run.sh')
