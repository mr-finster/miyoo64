#!/usr/bin/env python3
"""Stage a private PAL build for Onion. Keep the executable and the ROM local."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "miyoo" / "tools"))
from miyoo_pack import icon_64, tpl

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path, help="stripped yoshistory-pal")
    parser.add_argument("dest", type=Path, help="local staging root outside the repository")
    args = parser.parse_args()
    game = json.loads((ROOT / "miyoo/game.pal.json").read_text())
    data = args.binary.read_bytes()
    if (data[:6] != b"\x7fELF\x01\x01" or data[18:20] != b"\x28\x00"
            or game["rom"]["sha1"].encode() not in data or b"Yoshi Story PAL " not in data):
        parser.error("expected a Yoshi Story PAL ARM32 binary")
    folder = args.dest.resolve() / "App" / game["folder"]
    if ROOT.parent in folder.resolve().parents:
        parser.error("stage outside the repository")
    params = dict(TITLE=game["title"], FOLDER=game["folder"], EXE=game["exe"],
                  ENV=game["env"], ROMNAME=game["rom"]["name"], DATADIR="$DIR/data")
    files = {game["exe"]: data, "launch.sh": tpl("launch.sh", **params).encode(),
             "config.json": tpl("app_config.json", **params).encode(),
             "icon.png": icon_64((ROOT / "miyoo" / game["icon"]).read_bytes()),
             "full_resolution": b""}
    if any(marker in blob for marker in (b"/home/", b"/Users/", b"/root/", b"/dev/shm/", b"xmpmeta", b"Photoshop")
           for blob in files.values()):
        parser.error("host path or authoring metadata found")
    try:
        folder.mkdir(parents=True, exist_ok=False)
    except FileExistsError:
        parser.error(f"refusing to overwrite {folder}")
    for name, blob in files.items():
        path = folder / name
        path.write_bytes(blob)
        path.chmod(0o755 if name in (game["exe"], "launch.sh") else 0o644)
        print(hashlib.sha256(blob).hexdigest(), " " + name)

if __name__ == "__main__":
    main()
