#!/usr/bin/env python3
"""Install the extracted Linux build's launcher for the current user."""
import argparse, os, pathlib, shutil, subprocess
parser=argparse.ArgumentParser()
parser.add_argument('--build-dir',type=pathlib.Path,default=pathlib.Path(__file__).resolve().parent.parent)
args=parser.parse_args(); root=args.build_dir.resolve()
binary=root/'KRIV-Room.x86_64'; icon=root/'kriv.png'
if not binary.is_file() or not icon.is_file(): raise SystemExit('Expected KRIV-Room.x86_64 and kriv.png in --build-dir')
data=pathlib.Path(os.environ.get('XDG_DATA_HOME',pathlib.Path.home()/'.local/share'))
entry=data/'applications/kriv.desktop'; dest=data/'icons/hicolor/256x256/apps/kriv.png'
if entry.exists() and 'X-Kriv-Managed=true' not in entry.read_text(): raise SystemExit('A different kriv launcher already exists. Keep it or remove it explicitly before installing.')
def quote(p): return '"'+str(p).replace('\\','\\\\').replace('"','\\"').replace('`','\\`').replace('$','\\$').replace('%','%%')+'"'
entry.parent.mkdir(parents=True,exist_ok=True);dest.parent.mkdir(parents=True,exist_ok=True)
shutil.copyfile(icon,dest);binary.chmod(binary.stat().st_mode|0o111)
entry.write_text('[Desktop Entry]\nType=Application\nName=kriv\nComment=Plan rooms and arrange furniture\nExec='+quote(binary)+'\nIcon='+str(dest)+'\nTerminal=false\nCategories=Graphics;3DGraphics;\nStartupNotify=true\nStartupWMClass=kriv\nX-Kriv-Managed=true\n')
if shutil.which('desktop-file-validate'): subprocess.run(['desktop-file-validate',str(entry)],check=True)
print('Installed '+str(entry))
