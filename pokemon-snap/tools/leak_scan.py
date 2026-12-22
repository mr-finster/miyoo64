#!/usr/bin/env python3
"""Leak scan (snap-miyoo, from pw64-miyoo's): tools/leak_scan.py <rom.z64> <budget-for-exe> <exe> [other files...]
SNAP_TREE=<the build tree> adds the decompiled VPK0 streams (the decompilation's tools/vpk0_codec.py).

Every 32-byte block (with at least 8 distinct byte values) of the ROM and of every VPK0 stream in it decompressed,
each also with 16- and 32-bit units swapped and in the two mixed word shapes (the port's host order: the recipes'
byte orders, hh/tools/recipes.py), against every byte offset of each shipped file. The first shipped file (the
executable) may hold up to <budget> such windows; every other file none."""
import os, struct, sys
import numpy as np

M = np.uint64(0x9E3779B97F4A7C15)
def h4(q):
    x = q[:, 0] * M; x ^= q[:, 1]; x *= M; x ^= q[:, 2]; x *= M; x ^= q[:, 3]; x *= M
    return x

def blocks(raw):
    n = len(raw) // 32 * 32
    if n == 0:
        return np.zeros(0, np.uint64)
    b = np.frombuffer(raw[:n], np.uint8).reshape(-1, 32)
    srt = np.sort(b, axis=1)
    distinct = 1 + (np.diff(srt.astype(np.int16), axis=1) != 0).sum(1)
    return h4(np.frombuffer(raw[:n], '<u8').reshape(-1, 4)[distinct >= 8])

def inflated_assets(rom, tree):
    """every VPK0 stream in the ROM, decompressed with the decompilation's own codec (<tree>/tools/vpk0_codec.py):
    the main menu's and the intro's code and images, and the 80-byte unk_segment_AA18E0"""
    if not tree:
        return [], 0
    sys.path.insert(0, tree + '/tools')
    from vpk0_codec import decompress_vpk0
    out, i = [], rom.find(b'vpk0')
    while i >= 0:
        try:
            d, _used = decompress_vpk0(rom[i:])
            if len(d) >= 32:     # every stream a 32-byte block fits in (the 80-byte AA18E0 one too)
                out.append(bytes(d))
        except Exception:
            pass
        i = rom.find(b'vpk0', i + 4)
    return out, len(out)

def swapped(raw, w):
    n = len(raw) // w * w
    return np.frombuffer(raw[:n], np.uint8).reshape(-1, w)[:, ::-1].tobytes()
rom = open(sys.argv[1], 'rb').read()
if rom[:2] == b'\x37\x80':
    rom = swapped(rom, 2)
elif rom[:2] == b'\x40\x12':
    rom = swapped(rom, 4)
budget = int(sys.argv[2])
srcs = [rom]
assets, n = inflated_assets(rom, os.environ.get('SNAP_TREE'))
srcs += assets
# the port swaps words and halfwords to host order (and the two mixed word shapes the recipes use): look for those too
def shaped(raw, perm):
    n = len(raw) // 4 * 4
    return np.frombuffer(raw[:n], np.uint8).reshape(-1, 4)[:, perm].tobytes()
srcs += [swapped(s, w) for s in list(srcs) for w in (2, 4)] + [shaped(s, p) for s in list(srcs) for p in ([1, 0, 2, 3], [0, 1, 3, 2])]
H = np.unique(np.concatenate([blocks(s) for s in srcs]))
print('  sources: ROM, %d VPK0 streams: %d distinct blocks' % (n, len(H)))
bad = False
for k, f in enumerate(sys.argv[3:]):
    d = open(f, 'rb').read()
    hits = 0
    for o in range(8):
        m = (len(d) - o) // 8
        if m < 4:
            continue
        w = np.frombuffer(d[o:o + m * 8], '<u8')
        q = np.stack([w[i:len(w) - 3 + i] for i in range(4)], 1)
        hits += int(np.isin(h4(q), H).sum())
    b = budget if k == 0 else 0
    print('  %s: %d ROM blocks (budget %d)' % (f.rsplit('/', 1)[-1], hits, b))
    bad |= hits > b
sys.exit(1 if bad else 0)
