#!/usr/bin/env python3
"""Render the unchanged SVG mark as a transparent multi-size ICO."""
from pathlib import Path
import io, subprocess
from PIL import Image
root=Path(__file__).resolve().parents[2]
png=subprocess.check_output(["rsvg-convert","-w","256","-h","256",str(root/"assets/branding/kriv-mark.svg")])
Image.open(io.BytesIO(png)).save(root/"packaging/windows/kriv.ico",format="ICO",sizes=[(n,n) for n in (16,24,32,48,64,128,256)])
