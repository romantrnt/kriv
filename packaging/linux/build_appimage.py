#!/usr/bin/env python3
"""Wrap a verified Arch kit in a baseline-specific x86_64 AppImage."""
import argparse, hashlib, json, os, re, shutil, subprocess, tempfile, urllib.request, tarfile
from pathlib import Path
def sha(p):
    with p.open("rb") as f: return hashlib.file_digest(f,"sha256").hexdigest()
def safe(root,name):
    p=(root/name).resolve()
    if not p.is_relative_to(root): raise SystemExit("Unsafe path: "+name)
    return p
def download(url,p,digest):
    with urllib.request.urlopen(url,timeout=90) as src,p.open("wb") as out: shutil.copyfileobj(src,out)
    if sha(p)!=digest:
        p.unlink(); raise RuntimeError("SHA-256 mismatch: "+url)
def bundle_qt_notices(runtime):
    # Arch stores these as absolute directory aliases. Never follow them to
    # the build host. The matching, pinned qt6-base package is already here.
    source=runtime/"qt6-base/licenses/qt6-base"
    for package in ("qt6-svg","qt6-wayland"):
        target=runtime/package/"licenses"/package
        if not target.is_symlink(): continue
        if target.readlink()!=Path("/usr/share/licenses/qt6-base") or source.is_symlink() or not source.is_dir():
            raise SystemExit("Unknown Qt notice alias: "+str(target))
        if any(p.is_symlink() for p in source.rglob("*")):
            raise SystemExit("Unexpected link inside the Qt notice inventory")
        target.unlink()
        shutil.copytree(source,target)

def write_sums(payload):
    with (payload/"SHA256SUMS").open("w") as sums:
        for p in sorted(payload.rglob("*")):
            if p.is_file() and p.name!="SHA256SUMS": sums.write(sha(p)+"  "+p.relative_to(payload).as_posix()+"\n")
def portable_archive(payload,output,version,revision):
    # This runs only after the AppImage has been sealed. Keep the identical
    # binaries, codec plugins and runtime licences without requiring a mount.
    output.mkdir(parents=True,exist_ok=True)
    (payload/"run.sh").write_text(
        '#!/bin/sh\nset -eu\nHERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\n'
        'export KRIV_INSTALL_KIND=arch-portable\n'
        'export LD_LIBRARY_PATH="$HERE/lib§{LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\n'
        'exec "$HERE/kriv-qt" "$@"\n'.replace("§","$"))
    (payload/"run.sh").chmod(0o755)
    (payload/"START.txt").write_text(
        "Keep this directory intact. Run ./run.sh or ./run.sh /path/to/project.kriv.\n"
        "Qt, CAD, Cycles and OpenImageIO are included. No FUSE or runtime download is required.\n"
        "Use a compatible Arch x86-64 host with glibc, C++ runtime and graphics drivers.\n"
        "Updates: download the new build and extract it separately; this folder is not replaced in place.\n")
    write_sums(payload)
    label=f"kriv-{version}-arch-portable-x86_64"
    dest=output/(label+".tar.gz")
    with tarfile.open(dest,"w:gz",compresslevel=5) as arc:
        arc.add(payload,arcname=label)
    (output/"REVISION.txt").write_text(revision+"\n")
    (output/"SHA256SUMS").write_text(sha(dest)+"  "+dest.name+"\n")
    print(dest)
def build(a):
    if sha(a.archive)!=a.sha256 or sha(a.runtime)!=a.runtime_sha256: raise SystemExit("Input SHA-256 mismatch")
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+",a.version) or not re.fullmatch("[0-9a-f]{40}",a.revision):
        raise SystemExit("X.Y.Z and full source SHA required")
    a.output.mkdir(parents=True,exist_ok=True); a.cache.mkdir(parents=True,exist_ok=True)
    repo=Path(__file__).resolve().parents[2]
    with tempfile.TemporaryDirectory(prefix="kriv-appimage-",dir=a.output) as workname:
        work=Path(workname); appdir=work/"kriv.AppDir"; payload=appdir/"usr/lib/kriv"
        unpack=work/"original"; unpack.mkdir()
        with tarfile.open(a.archive) as t: t.extractall(unpack,filter="data")
        revs=list(unpack.glob("*/REVISION.txt"))
        if len(revs)!=1 or revs[0].read_text().strip()!=a.revision: raise SystemExit("Wrong Arch source SHA")
        src=revs[0].parent
        if (src/"BUILD.txt").read_text().splitlines()[0].strip()!="kriv "+a.version:
            raise SystemExit("Application version differs from AppImage version")
        subprocess.run(["sha256sum","--quiet","-c","SHA256SUMS"],cwd=src,check=True)
        shutil.copytree(src,payload); (payload/"make-portable.py").unlink(missing_ok=True)
        packages=json.loads((payload/"arch-runtime.json").read_text()); provenance=[]
        for owner,e in packages.items():
            name=e["filename"]; digest=e["sha256"]; package=Path("/var/cache/pacman/pkg")/name
            if not package.is_file() or sha(package)!=digest:
                package=a.cache/name
                if not package.is_file() or sha(package)!=digest:
                    if not a.download: raise SystemExit("Missing "+name+"; pass --download")
                    urls=["https://geo.mirror.pkgbuild.com/"+e["repo"]+"/os/x86_64/"+name,
                          "https://archive.archlinux.org/packages/"+owner[0]+"/"+owner+"/"+name]
                    for url in urls:
                        try: download(url,package,digest); break
                        except (OSError,RuntimeError) as error: print(str(error),flush=True)
                    else: raise SystemExit("No verified package: "+name)
            print(owner,e["version"],flush=True)
            with tempfile.TemporaryDirectory(dir=work) as scratchname:
                scratch=Path(scratchname)
                wanted=sorted({f["path"] for f in e["files"]})
                listing=subprocess.check_output(["bsdtar","-tf",str(package)],text=True).splitlines()
                notices=[n for n in listing if n.startswith("usr/share/licenses/") and not n.endswith("/")]
                subprocess.run(["bsdtar","-xf",str(package),"-C",str(scratch),"--",*wanted,*notices,".PKGINFO"],check=True)
                for f in e["files"]:
                    origin=safe(scratch,f["path"])
                    if sha(origin)!=f["sha256"]: raise SystemExit("Changed runtime: "+f["path"])
                    dest=safe(payload,f["target"]); dest.parent.mkdir(parents=True,exist_ok=True); shutil.copyfile(origin,dest)
                lic=payload/"licenses/arch-runtime"/owner; lic.mkdir(parents=True,exist_ok=True)
                shutil.copyfile(scratch/".PKGINFO",lic/"PKGINFO")
                if (scratch/"usr/share/licenses").exists():
                    shutil.copytree(scratch/"usr/share/licenses",lic/"licenses",dirs_exist_ok=True,symlinks=True)
            provenance.append({"package":owner,"version":e["version"],"filename":name,"sha256":digest,
                "archive":"https://archive.archlinux.org/packages/"+owner[0]+"/"+owner+"/"+name,
                "source_recipe":"https://gitlab.archlinux.org/archlinux/packaging/packages/"+owner})
        bundle_qt_notices(payload/"licenses/arch-runtime")
        common=Path("/usr/share/licenses/common")
        if common.is_dir(): shutil.copytree(common,payload/"licenses/arch-runtime/common",symlinks=True)
        (payload/"qt.conf").write_text("[Paths]\nPrefix=.\nPlugins=plugins\n")
        (payload/"START.txt").write_text("kriv AppImage candidate. Start it, or pass a .kriv path.\n"
            "Pinned Qt/CAD/imaging runtime; compatible host glibc, C++ runtime and graphics drivers required.\n"
            "Built from the Arch kit. This is not a universal Linux compatibility claim.\n")
        (payload/"licenses/arch-runtime/SOURCES.json").write_text(json.dumps(provenance,indent=2)+"\n")
        (appdir/"AppRun").write_text('#!/bin/sh\nset -eu\nHERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\n'
            'export KRIV_INSTALL_KIND=appimage\nexport LD_LIBRARY_PATH="$HERE/usr/lib/kriv/lib§{LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\n'
            'exec "$HERE/usr/lib/kriv/run.sh" "$@"\n'.replace("§","$"))
        (appdir/"AppRun").chmod(0o755)
        (appdir/"kriv.desktop").write_text("[Desktop Entry]\nType=Application\nName=kriv\n"
            "Comment=Room planning, constrained CAD and local rendering\nExec=AppRun %f\nIcon=kriv\n"
            "Terminal=false\nCategories=Graphics;3DGraphics;Engineering;\nMimeType=application/x-kriv;\n")
        shutil.copyfile(repo/"assets/branding/kriv-mark.svg",appdir/"kriv.svg"); (appdir/".DirIcon").symlink_to("kriv.svg")
        env=dict(os.environ,QT_QPA_PLATFORM="offscreen",LD_LIBRARY_PATH=str(payload/"lib")); reports={}
        for binary in [payload/"kriv-qt",payload/"render/cycles"]:
            report=subprocess.check_output(["ldd",str(binary)],env=env,text=True)
            if "not found" in report: raise SystemExit(report)
            reports[binary.name]=report.replace(str(payload),"$APPDIR/usr/lib/kriv")
        if subprocess.check_output([appdir/"AppRun","--revision"],env=env,text=True).strip()!=a.revision:
            raise SystemExit("AppRun revision mismatch")
        if subprocess.check_output([appdir/"AppRun","--version"],env=env,text=True).strip()!="kriv "+a.version:
            raise SystemExit("AppRun application version mismatch")
        write_sums(payload)
        output=a.output/f"kriv-{a.version}-linux-x86_64.AppImage"; squash=work/"payload.squashfs"
        subprocess.run(["mksquashfs",str(appdir),str(squash),"-noappend","-all-root","-comp","zstd",
                        "-Xcompression-level","8","-processors","2"],check=True)
        with output.open("wb") as dst:
            for part in (a.runtime,squash):
                with part.open("rb") as stream: shutil.copyfileobj(stream,dst)
        output.chmod(0o755)
        glibc,glibcxx=set(),set()
        for binary in payload.rglob("*"):
            if not binary.is_file(): continue
            with binary.open("rb") as stream:
                if stream.read(4)!=b"\x7fELF": continue
            versions=subprocess.check_output(["readelf","--version-info",str(binary)],text=True,stderr=subprocess.DEVNULL)
            glibc.update(re.findall(r"\bGLIBC_([0-9]+(?:\.[0-9]+)+)\b",versions))
            glibcxx.update(re.findall(r"\bGLIBCXX_([0-9]+(?:\.[0-9]+)+)\b",versions))
        version_key=lambda value:tuple(map(int,value.split(".")))
        record={"minimum_glibc":max(glibc,key=version_key) if glibc else "unknown",
            "minimum_glibcxx":max(glibcxx,key=version_key) if glibcxx else "unknown",
            "version":a.version,"application_revision":a.revision,"arch_archive_sha256":a.sha256,
            "runtime_sha256":a.runtime_sha256,"appimage_sha256":sha(output),"bundled_packages":provenance,
            "baseline":"Arch kit; compatible host glibc, C++ runtime and graphics drivers required","ldd":reports}
        output.with_name(output.name+".json").write_text(json.dumps(record,indent=2)+"\n")
        output.with_name(output.name+".sha256").write_text(sha(output)+"  "+output.name+"\n")
        print(output)
        if a.portable: portable_archive(payload,a.portable,a.version,a.revision)
if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    for name in ("archive","sha256","revision","version","runtime","runtime-sha256","output","cache"):
        p.add_argument("--"+name,required=True,type=Path if name in ("archive","runtime","output","cache") else str)
    p.add_argument("--portable",type=Path,help="Also write an extracted-runtime tarball with run.sh")
    p.add_argument("--download",action="store_true"); build(p.parse_args())
