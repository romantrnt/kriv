# SPDX-License-Identifier: MIT
"""Exercise the shipped library and a saved copy with the actual installed editor."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify(exe, demo, chair, work):
    work.mkdir()
    model = work / "woven-chair.glb"
    shutil.copyfile(chair, model)
    manifest = work / "public.json"
    item = {"id": "studio-chair", "name": "Studio chair", "file": model.name,
            "category": "Chairs", "root": 0, "metresPerUnit": 1}
    manifest.write_text(json.dumps({"schema": "kriv.asset-library", "version": 1,
                                    "name": "Public samples", "assets": [item]}), encoding="utf-8")
    before = digest(demo)
    results = work / "check"
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", KRIV_SCENE_LIBRARY=str(manifest),
               KRIV_SCENE_ASSET_NAME=item["name"])
    subprocess.run([exe, "--verify-scene-library", results, demo],
                   cwd=work, env=env, check=True, timeout=90)
    receipt = json.loads((results / "result.json").read_text(encoding="utf-8"))
    for step in ("passed", "source_unchanged", "actual_library_picker",
                 "actual_library_insert", "actual_planner_drag", "save_as_copy"):
        if receipt.get(step) is not True:
            raise SystemExit("Missing control check: " + step)
    if receipt["name"] != item["name"] or receipt["objects_before"] + 1 != receipt["objects_after"]:
        raise SystemExit("Wrong inserted model or item count")
    saved = results / "inserted-moved.kriv"
    reopened = work / "reopened.kriv"
    subprocess.run([exe, "--roundtrip-to", reopened, saved], cwd=work, env=env,
                   check=True, timeout=60)
    snapshot = json.loads(saved.read_text(encoding="utf-8"))
    if json.loads(reopened.read_text(encoding="utf-8")) != snapshot:
        raise SystemExit("Reopened scene differs from the copy saved by the editor")
    if receipt["new_asset"] not in snapshot["assets"] or not any(
            obj.get("id") == receipt["new_object"] and obj.get("asset") == receipt["new_asset"]
            for obj in snapshot["objects"]):
        raise SystemExit("Inserted model did not survive reopen")
    if before != receipt["source_sha256"] or digest(demo) != before:
        raise SystemExit("Original demo was modified")
    print("PASS installed Library: pick JSON, place, drag, Save As, reopen, source intact")


if __name__ == "__main__":
    installation, output = [Path(p).resolve() for p in sys.argv[1:]]
    verify(installation / "kriv-qt.exe", installation / "living-room.kriv",
           installation / "woven-chair.glb", output)
