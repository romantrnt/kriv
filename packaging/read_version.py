#!/usr/bin/env python3
"""Print the native application version used by all candidate packagers."""
from pathlib import Path
import re
def version():
    source=Path(__file__).resolve().parents[1]/"qt/CMakeLists.txt"
    match=re.search(r'^set\(KRIV_VERSION "((?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*))"\)$',source.read_text(),re.M)
    if not match: raise SystemExit("A canonical native X.Y.Z version is required")
    return match.group(1)
if __name__=="__main__": print(version())
