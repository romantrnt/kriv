"""The wrappers must reject an older executable labelled as the requested release."""
import argparse, hashlib, importlib.util, io, tarfile, tempfile, unittest, zipfile
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
def module(path):
    spec=importlib.util.spec_from_file_location(path.stem,path)
    result=importlib.util.module_from_spec(spec);spec.loader.exec_module(result);return result
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
class VersionGate(unittest.TestCase):
    def test_windows_does_not_relabel_070_as_080(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name); archive=root/"old.zip"; revision="f"*40
            with zipfile.ZipFile(archive,"w") as z:
                z.writestr("old/REVISION.txt",revision+"\n");z.writestr("old/BUILD.txt","kriv 0.7.0\n")
            args=argparse.Namespace(archive=archive,sha256=sha(archive),revision=revision,version="0.8.0",
                output=root/"output",makensis="must-not-run")
            with self.assertRaisesRegex(SystemExit,"version differs"):
                module(ROOT/"packaging/windows/build_installer.py").build(args)
    def test_appimage_does_not_relabel_070_as_080(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name); archive=root/"old.tar.gz"; revision="f"*40
            with tarfile.open(archive,"w:gz") as t:
                for path,data in {"old/REVISION.txt":revision+"\n","old/BUILD.txt":"kriv 0.7.0\n"}.items():
                    value=data.encode(); item=tarfile.TarInfo(path);item.size=len(value);t.addfile(item,io.BytesIO(value))
            runtime=root/"runtime";runtime.write_bytes(b"non-executed test runtime")
            args=argparse.Namespace(archive=archive,sha256=sha(archive),revision=revision,version="0.8.0",
                output=root/"output",runtime=runtime,runtime_sha256=sha(runtime),cache=root/"cache",download=False)
            with self.assertRaisesRegex(SystemExit,"version differs"):
                module(ROOT/"packaging/linux/build_appimage.py").build(args)
if __name__=="__main__":unittest.main()
