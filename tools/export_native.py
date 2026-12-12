#!/usr/bin/env python3
"""Build the portable native preview with an explicitly selected official Godot binary.
A normal Godot export-template preset is restored after the build.
"""
import argparse
import pathlib
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument('--godot', required=True, help='Absolute official Godot 4.7.2+ executable path')
parser.add_argument('--template', help='Optional official Linux release-template ELF')
args = parser.parse_args()
template = pathlib.Path(args.template).resolve() if args.template else None
root = pathlib.Path(__file__).resolve().parent.parent
binary = pathlib.Path(args.godot).resolve()
if not binary.is_file():
    raise SystemExit('Godot executable does not exist')
with binary.open('rb') as selected_binary:
    if selected_binary.read(4) != b'\x7fELF':
        raise SystemExit('Select the actual Linux Godot ELF executable, not a shell launcher or symlink to a wrapper')
preset = root / 'export_presets.cfg'
original = preset.read_text()
try:
    selected = original.replace('custom_template/debug=""', f'custom_template/debug="{binary}"').replace('custom_template/release=""', f'custom_template/release="{template or binary}"')
    preset.write_text(selected)
    (root / 'build').mkdir(exist_ok=True)
    subprocess.run([str(binary), '--headless', '--path', str(root), '--editor', '--quit'], check=True)
    subprocess.run([str(binary), '--headless', '--path', str(root), '--export-release', 'Linux', 'build/KRIV-Room.x86_64'], check=True)
finally:
    preset.write_text(original)
