"""Build the optional user-local runtime lock from the exact tested Arch installation."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

root = Path(sys.argv[1]).resolve()
plugins = Path('/usr/lib/qt6/plugins')
members = {}
entries = []
for pattern in ('platforms/libqxcb.so', 'platforms/libqwayland.so', 'platforms/libqoffscreen.so',
                'tls/*.so', 'imageformats/libqjpeg.so', 'imageformats/libqsvg.so', 'iconengines/libqsvgicon.so',
                'xcbglintegrations/*.so', 'wayland-graphics-integration-client/*.so',
                'wayland-decoration-client/*.so', 'wayland-shell-integration/*.so'):
    for plugin in sorted(plugins.glob(pattern)):
        members['plugins/' + plugin.relative_to(plugins).as_posix()] = plugin.resolve()
        entries.append(plugin)
for required in ('libqxcb.so', 'libqwayland.so', 'libqoffscreen.so'):
    if 'plugins/platforms/' + required not in members:
        raise SystemExit('Missing Qt platform plugin: ' + required)

# HTTPS update checks need the matching TLS backend and OpenSSL runtime.
if 'plugins/tls/libqopensslbackend.so' not in members:
    raise SystemExit('Missing Qt OpenSSL TLS backend')
for name in ('libssl.so', 'libcrypto.so'):
    library = Path('/usr/lib')/name
    if not library.is_file():
        raise SystemExit('Missing HTTPS runtime: '+name)
    source = library.resolve()
    members['lib/'+name] = source
    dynamic = subprocess.check_output(['readelf', '-d', source], text=True)
    match = re.search(r'\(SONAME\).*?\[([^\]]+)\]', dynamic)
    if not match:
        raise SystemExit('Missing SONAME: '+name)
    members['lib/'+match.group(1)] = source

# GL drivers, libc, GCC runtimes and the desktop stack come from the host.
selected = re.compile(r'^lib(?:Qt6|TK|OpenImageIO|OpenColorIO|pugixml|jxl|openjph|jbig|crypto|ssl|tbb|hwy|Imath|OpenEXR|IlmThread|Iex|yaml-cpp|pystring|minizip-ng|fmt)')
for binary in [root/'kriv-qt', root/'render/cycles', *entries]:
    report = subprocess.check_output(['ldd', binary], text=True)
    if 'not found' in report:
        raise SystemExit(report)
    for name, source in re.findall(r'^\s*(\S+) => (/usr/lib/\S+)', report, re.M):
        if selected.match(name):
            members['lib/' + name] = Path(source).resolve()

def pacman(*args):
    return subprocess.check_output(['pacman', *args], text=True).strip()

packages = {}
for dest, path in sorted(members.items()):
    owner = pacman('-Qoq', path)
    if owner not in packages:
        installed = pacman('-Q', owner)
        name, version, sha, filename, repo = pacman('-Spdd', '--print-format', '%n %v %h %f %r', owner).split()
        if installed != name + ' ' + version or not re.fullmatch(r'[a-f0-9]{64}', sha):
            raise SystemExit('Arch sync DB does not match build host: ' + owner)
        packages[owner] = dict(version=version, sha256=sha, filename=filename, repo=repo, files=[])
    with path.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
    packages[owner]['files'].append(dict(path=str(path.relative_to('/')), target=dest, sha256=digest))
(root/'arch-runtime.json').write_text(json.dumps(packages, indent=2) + '\n')
print('Local runtime lock:', len(members), 'files in', len(packages), 'Arch packages')
