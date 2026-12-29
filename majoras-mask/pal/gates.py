#!/usr/bin/env python3
"""The release gates of the US zip (tools/build_miyoo.sh), on the PAL zip as it ships. All fatal.

usage: gates.py <zip> <Europe Rev 1 ROM> <mm tree with hh/tools>

  2. leak scan: every 32-byte block of the ROM and of the decompressed ROM (blocks with fewer than 8 distinct byte values
     skipped) against every byte offset of every file in the zip. The executable: at most 1024 windows at 8-byte steps,
     as for the US game (tables the decompilation's own sources compile to). Every other file: none.
  M. no authoring metadata or host paths in anything that ships;
  3. no ROM, no data pack, no text file, and only the launchers' and the game's own folders.
"""
import re
import sys
import zipfile
import zlib
from pathlib import Path

import numpy as np

APP = "App/MajorasMaskPAL/"
M = np.uint64(0x9E3779B97F4A7C15)


def h4(q):
    x = q[:, 0] * M
    x ^= q[:, 1]
    x *= M
    x ^= q[:, 2]
    x *= M
    x ^= q[:, 3]
    x *= M
    return x


def blocks(raw):
    n = len(raw) // 32 * 32
    srt = np.sort(np.frombuffer(raw[:n], np.uint8).reshape(-1, 32), axis=1)
    distinct = 1 + (np.diff(srt.astype(np.int16), axis=1) != 0).sum(1)
    return h4(np.frombuffer(raw[:n], "<u8").reshape(-1, 4)[distinct >= 8])


def main(path, rom, tree):
    sys.path.insert(0, str(Path(tree) / "hh/tools"))
    from mm_recipes import decompressed_image
    raw = Path(rom).read_bytes()
    known = np.unique(np.concatenate([blocks(raw), blocks(bytes(decompressed_image(raw, 0x1A8D0, 0x304F040)[0]))]))
    bad = []
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        for name in names:
            data = archive.read(name)
            if re.search(rb"xmpmeta|Photoshop|/Users/|/home/|/root/", data):
                bad.append("metadata or a host path in " + name)
            if name == APP + "mm_recipes.bin":
                data = data[:64] + zlib.decompress(data[64:])  # the op stream too
            hits = 0  # known is sorted (np.unique)
            for o in range(8):
                m = (len(data) - o) // 8
                if m < 4:
                    continue
                w = np.frombuffer(data[o:o + m * 8], "<u8")
                x = h4(np.stack([w[i:len(w) - 3 + i] for i in range(4)], 1))
                hits += int((known[np.minimum(np.searchsorted(known, x), len(known) - 1)] == x).sum())
            budget = 1024 if name == APP + "mm" else 0
            if hits or budget:
                print("  %s: %d ROM blocks (budget %d)" % (name, hits, budget))
            if hits > budget:
                bad.append("ROM blocks in " + name)
    game = {"mm", "mm_recipes.bin", "launch.sh", "config.json", "icon.png", "full_resolution"}
    have = {n[len(APP):] for n in names if n.startswith(APP) and not n.endswith("/") and not n.startswith(APP + "guide/")}
    bad += ["%s: missing or not the game's" % n for n in sorted(have ^ game)]
    bad += ["%s does not belong here" % n for n in names if n.startswith("App/") and not n.startswith(APP) and n != "App/"]
    bad += ["%s must not ship" % n for n in names if n.lower().endswith((".md", ".txt", ".z64", ".v64", ".n64", ".bin"))
            and n != APP + "mm_recipes.bin"]
    if bad:
        sys.exit("FAIL: " + "; ".join(bad))
    print("  %s: %d files, the US game's gates 2, M and 3 passed" % (Path(path).name, len(names)))


if __name__ == "__main__":
    main(*sys.argv[1:4])
