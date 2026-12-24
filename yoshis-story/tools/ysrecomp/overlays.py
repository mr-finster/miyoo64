"""overlays.py: the relocated overlays of a Yoshi's Story (USA) ROM, found from the ROM itself.

The game's data (each object's and level's load list) names an overlay by four words: its ROM start and end and the
address it was linked for, start and end. The 304 of them were linked end to end from 0x80400040 to 0x807C6D00, past
the 4 MB the game has: it loads one into its heap and moves the code there itself, from the relocation table at the
overlay's end:
    text size, data size, rodata size, bss size, number of entries, the entries, ..., the last word: the table's
    distance from the end
An entry: bits 30-31 the part (1 text, 2 data, 3 rodata), 24-29 the kind (2 a word, 4 a jal, 5 / 6 a lui and its low
half), 0-23 the offset in the part.

The port has 8 MB, and the upper 4 are free: each overlay is put where it was linked for (hh_ys.c), so nothing is
relocated and all of them are one flat program."""
import struct
from analyze import Section, Program, discover


def find_overlays(rom):
    """{(rom0, rom1, vram0, vram1)}, every group of four such words with a sound relocation table at the end"""
    n = len(rom) // 4
    w = struct.unpack(">%dI" % n, rom[:4 * n])
    out = set()
    for k in range(n - 3):
        a, b, c, e = w[k:k + 4]
        if 0x1000 <= a < b <= len(rom) and 0x80400000 <= c < e <= 0x80800000 and not (a | b) & 15 and e - c >= b - a:
            r = b - w[b // 4 - 1]
            if not a <= r <= b - 24 or r & 3:
                continue
            t, d, ro, bss, cnt = w[r // 4:r // 4 + 5]
            if t + d + ro == r - a and r + 20 + 4 * cnt <= b and e - c == b - a + bss:
                out.add((a, b, c, e))
    ov = sorted(out, key=lambda x: x[2])
    assert ov, "no overlays found"
    for x, y in zip(ov, ov[1:]):
        assert x[3] <= y[2], "overlays share addresses"
    return ov


def overlay_program(rom, ent):
    """(section, {start: Func}): the functions of one overlay at the address it was linked for"""
    r0, r1, v0, v1 = ent
    d = rom[r0:r1]
    W = lambda o: struct.unpack_from(">I", d, o)[0]
    r = len(d) - W(len(d) - 4)
    t, da, ro, bss, cnt = struct.unpack_from(">5I", d, r)
    base = {1: 0, 2: t, 3: t + da}
    sec = Section("ovl_%06X" % r0, v0, d, rom=r0)
    sec.text_end = v0 + t
    ents, hi = {v0}, {}
    for k in range(cnt):
        q = W(r + 20 + 4 * k)
        o, kind = base[q >> 30] + (q & 0xFFFFFF), q >> 24 & 0x3F
        x = W(o)
        if kind == 4:
            ents.add(0x80000000 | (x & 0x3FFFFFF) << 2)
        elif kind == 2 and q >> 30 == 2:       # a pointer in the data (in the rodata they are jump tables)
            ents.add(x)
        elif kind == 5:
            hi[x >> 16 & 31] = x & 0xFFFF
        elif kind == 6 and (x >> 21 & 31) in hi and x >> 26 == 9:
            lo = x & 0xFFFF
            ents.add(((hi[x >> 21 & 31] << 16) + lo - (0x10000 if lo & 0x8000 else 0)) & 0xFFFFFFFF)
    ents = {a for a in ents if v0 <= a < v0 + t and not a & 3}
    q = Program(rom, [sec], {"entry": v0, "main_entry": v0}, entries=ents)
    funcs = discover(q, ents)
    for f in funcs.values():
        assert not f.bad or f.start not in ents, "overlay %06X: %08X %s" % (r0, f.start, f.bad)
    return sec, {s: f for s, f in funcs.items() if not f.bad}
