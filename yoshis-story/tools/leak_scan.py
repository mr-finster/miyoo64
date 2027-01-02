#!/usr/bin/env python3
"""Leak scan: tools/leak_scan.py <rom.z64> <budget-for-exe> <exe> [other shipped files...]

Every 32-byte block (with at least 8 distinct byte values) of the ROM and of inflated raw-deflate streams,
plus decoded SMSR00 resources for the PAL dump, each also with 16- and 32-bit units swapped (the port's host order), against
every byte offset of each shipped file. The first shipped file (the executable) may hold up to <budget> such windows;
every other file none."""
import struct, sys, zlib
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

def smsr_assets(rom):
    """NYSP 0x8006FB50 uses separate control and literal streams."""
    start = 0
    while True:
        off = rom.find(b"SMSR00", start)
        if off < 0:
            return
        start = off + 6
        size, split = struct.unpack_from(">II", rom, off + 8)
        pos = off + 16
        lit = limit = pos + split
        if not (0 < size <= 0x800000 and pos < limit <= len(rom)):
            raise ValueError(f"invalid SMSR00 header at {off:#x}")
        out = bytearray()
        while len(out) < size:
            flags, = struct.unpack_from(">H", rom, pos)
            pos += 2
            for bit in reversed(range(16)):
                if flags & (1 << bit):
                    out.append(rom[lit])
                    lit += 1
                else:
                    ref, = struct.unpack_from(">H", rom, pos)
                    pos += 2
                    distance = (ref & 0xfff) + 1
                    for _ in range((ref >> 12) + 3):
                        out.append(out[-distance])
                if len(out) >= size:
                    break
        if len(out) != size or pos > limit:
            raise ValueError(f"invalid SMSR00 stream at {off:#x}")
        yield bytes(out)


def inflated_assets(rom):
    # Probing at every 16 bytes must not copy a 2 MiB slice for each probe.
    rom = memoryview(rom)
    out, i = [], 0x1000
    while i < len(rom):
        try:
            z = zlib.decompressobj(-15)
            # Most candidate streams are invalid or end within a few bytes.
            # Only feed the rest when needed, to avoid large unused_data copies.
            end = min(i + 512, len(rom))
            d = z.decompress(rom[i:end])
            if not z.eof:
                more = min(i + 0x200000, len(rom))
                d += z.decompress(rom[end:more])
                end = more
            if z.eof and len(d) >= 512:
                out.append(d)
                i += (end - i - len(z.unused_data) + 15) & ~15
                continue
        except zlib.error:
            pass
        i += 16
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
assets, n = inflated_assets(rom)
srcs += assets
if rom[0x3b:0x40] == b"NYSP\0":
    packed = list(smsr_assets(rom))
    if len(packed) != 707:
        sys.exit(f"expected 707 PAL SMSR00 streams, found {len(packed)}")
    print("  PAL: %d SMSR00 assets, %d bytes" % (len(packed), sum(map(len, packed))))
    srcs += packed
# the port swaps words and halfwords to host order: look for those too
srcs += [swapped(s, w) for s in list(srcs) for w in (2, 4)]
H = np.unique(np.concatenate([blocks(s) for s in srcs]))
print('  sources: ROM, %d inflated streams: %d distinct blocks' % (n, len(H)))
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
        # As in sf-rush, H is sorted by np.unique. Check the insertion point.
        v = h4(q)
        hits += int((H[np.minimum(np.searchsorted(H, v), len(H) - 1)] == v).sum())
    b = budget if k == 0 else 0
    print('  %s: %d ROM blocks (budget %d)' % (f.rsplit('/', 1)[-1], hits, b))
    bad |= hits > b
sys.exit(1 if bad else 0)
