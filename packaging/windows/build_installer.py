#!/usr/bin/env python3
"""Wrap a verified kriv Windows portable ZIP without changing it."""
import argparse, hashlib, json, os, re, subprocess, tempfile, zipfile
from pathlib import Path, PurePosixPath

def sha(p):
    with p.open("rb") as f: return hashlib.file_digest(f, "sha256").hexdigest()

def quote(s):
    if any(c in s for c in '\r\n"'): raise ValueError("Unsupported filename")
    return s.replace("$", "$$")

def build(a):
    archive = a.archive.resolve()
    if sha(archive) != a.sha256.lower(): raise SystemExit("ZIP SHA-256 mismatch")
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", a.version): raise SystemExit("Use X.Y.Z")
    if not re.fullmatch("[0-9a-f]{40}", a.revision): raise SystemExit("Full source SHA required")
    root = Path(__file__).resolve().parents[2]
    a.output.mkdir(parents=True, exist_ok=True)
    output = a.output.resolve() / f"kriv-{a.version}-windows-x64-setup.exe"
    with tempfile.TemporaryDirectory(prefix="kriv-installer-") as scratch:
        work = Path(scratch)
        with zipfile.ZipFile(archive) as z:
            seen = set()
            for item in z.infolist():
                p = PurePosixPath(item.filename)
                if (p.is_absolute() or ".." in p.parts or "\\" in item.filename or ":" in item.filename
                    or item.filename.casefold() in seen or (item.external_attr >> 16) & 0o170000 == 0o120000):
                    raise SystemExit("Unsafe or duplicate ZIP entry")
                seen.add(item.filename.casefold())
            z.extractall(work)
        revs = list(work.glob("*/REVISION.txt"))
        if len(revs) != 1 or revs[0].read_text().strip() != a.revision:
            raise SystemExit("Wrong portable revision")
        payload = revs[0].parent.resolve()
        if (payload/"BUILD.txt").read_text().splitlines()[0].strip() != "kriv "+a.version:
            raise SystemExit("Application version differs from installer version")
        for name in ("kriv-qt.exe","render/cycles.exe","platforms/qwindows.dll","SHA256SUMS","LICENSE","THIRD_PARTY_NOTICES.md"):
            if not (payload/name).is_file(): raise SystemExit("Incomplete package: "+name)
        for line in (payload/"SHA256SUMS").read_text(encoding="utf-8-sig").splitlines():
            digest, name = line[:64], line[66:]
            p = (payload/name).resolve()
            if not p.is_relative_to(payload): raise SystemExit("Unsafe portable path: "+name)
            if not re.fullmatch("[0-9a-f]{64}",digest) or sha(p)!=digest:
                raise SystemExit("Portable SHA-256 differs: "+name)
        install, uninstall, dirs = [], [], set()
        for p in sorted(x for x in payload.rglob("*") if x.is_file()):
            rel = p.relative_to(payload)
            parent = str(rel.parent).replace("/", "\\")
            destination = "$INSTDIR"+("\\"+parent if parent!="." else "")
            install += ['SetOutPath "'+quote(destination).replace("$$INSTDIR","$INSTDIR")+'"',
                        "SetOverwrite off" if p.suffix.lower()==".kriv" else "SetOverwrite on",
                        'File "'+quote(str(p))+'"']
            # Do not remove projects, including edited bundled examples.
            if p.suffix.lower()!=".kriv":
                uninstall.append('Delete "$INSTDIR\\'+quote(str(rel).replace("/","\\"))+'"')
            dirs.update(str(d).replace("/","\\") for d in rel.parents if str(d)!=".")
        uninstall += ['RMDir "$INSTDIR\\'+quote(d)+'"' for d in sorted(dirs,key=lambda d:(-d.count("\\"),d))]
        s=(root/"packaging/windows/installer.nsi.in").read_text()
        values={"@VERSION@":a.version,"@VERSION4@":a.version+".0","@REVISION@":a.revision,
                "@ICON@":quote(str(root/"packaging/windows/kriv.ico")),"@OUTPUT@":quote(str(output)),
                "@INSTALL_FILES@":"\n".join(install),"@UNINSTALL_FILES@":"\n".join(uninstall)}
        for k,v in values.items(): s=s.replace(k,v)
        script=work/"installer.nsi"; script.write_text(s,encoding="utf-8")
        subprocess.run([a.makensis,str(script)],check=True)
    if sha(archive)!=a.sha256.lower(): raise SystemExit("Input archive changed")
    manifest={"version":a.version,"application_revision":a.revision,"portable_sha256":a.sha256.lower(),
              "installer":output.name,"installer_sha256":sha(output),"signing":"unsigned",
              "projects_preserved_on_upgrade_and_uninstall":True}
    output.with_name(output.name+".json").write_text(json.dumps(manifest,indent=2)+"\n")
    output.with_name(output.name+".sha256").write_text(sha(output)+"  "+output.name+"\n")
    print(output)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("archive","sha256","revision","version","output"):
        p.add_argument("--"+name,required=True,type=Path if name in ("archive","output") else str)
    p.add_argument("--makensis",default=os.getenv("MAKENSIS","makensis"))
    build(p.parse_args())
