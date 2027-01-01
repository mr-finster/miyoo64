"""overlays.py: the code overlays of a Mario Party 3 (USA or Europe) ROM, found by our own analysis.

The main segment holds a table of the game's overlays: 9 words a record (ROM start, ROM end, load address, text start,
text end, data start, data end, bss start, bss end), the load address equal to the text start, the ROM range as long as
text and data together. Every record that fits that shape is an overlay. Two load addresses: 0x801059A0 (EU 0x80105870, the scenes:
title, menus, the boards, the minigames) and 0x800D6B70 (EU 0x800D69F0, three larger ones below it, loaded together with a scene). The
overlays are stored raw (no compression): a load is a PI DMA of the record's ROM range to its address."""
import struct

from analyze import Section, Program, discover, at_boundary


def find_overlay_table(rom, main):
    """[(index, rom, rom_end, vram, text_end)] of the overlay table's records, in table order (index = the record's
    position, empty records included in the count but not returned)"""
    recs = []
    lo, hi = main.rom, main.rom + len(main.data)
    o = lo
    while o + 36 <= hi:
        r0, r1, v, t0, t1, d0, d1, b0, b1 = struct.unpack_from(">9I", rom, o)
        if (0x80000000 <= v < 0x80800000 and v == t0 and t0 <= t1 == d0 <= d1 == b0 <= b1 and r0 <= r1 <= len(rom)
                and r1 - r0 == d1 - v and r0 % 4 == 0):
            recs.append((o, r0, r1, v, t1))
            o += 36
            continue
        o += 4
    # the table: the longest run of consecutive records
    best, run = [], []
    for rec in recs:
        if run and rec[0] != run[-1][0] + 36:
            run = []
        run.append(rec)
        if len(run) > len(best):
            best = list(run)
    out = []
    for k, (o, r0, r1, v, t1) in enumerate(best):
        if r1 > r0 and t1 > v:
            out.append((k, r0, r1, v, t1))
    return out, (best[0][0] if best else None)


def jal_targets(rom, r, n):
    """every jal target in rom[r:r+n]"""
    out = set()
    for o in range(r, r + n - 3, 4):
        w = struct.unpack_from(">I", rom, o)[0]
        if w >> 26 == 3:
            out.add(0x80000000 | ((w & 0x03FFFFFF) << 2))
    return out


def overlay_funcs(rom, info, idx, r, v, text_end, size, entries, external):
    """the functions of one overlay: its text analysed on its own, with the functions outside it that its code calls
    or jumps to (the main segment, the other load address's overlays) known as functions there. entries: calls from
    elsewhere into this range (other overlays' code, meant for whichever overlay is there); one that falls inside a
    function this overlay's own analysis finds is that function's code, not a start (it is another overlay's)."""
    def run(ents):
        sec = Section("ovl%d" % idx, v, rom[r:r + size], rom=r)
        sec.text_end = text_end
        q = Program(rom, [sec], info, entries=set(ents))
        funcs = discover(q, set(ents) | set(external))
        return q, {s: f for s, f in funcs.items() if v <= s < text_end and not f.bad}
    q, of = run({v})
    inside = set()
    for s, f in of.items():
        inside |= {a for a in f.insns if a != s}
    more = set()
    for c in entries:
        if v < c < text_end and c not in of and c not in inside and at_boundary(q, c):
            i = q.insn(c)
            if i is not None and i.op not in ("?", "nop"):
                more.add(c)
    if more:
        q, of = run({v} | more)
    return of
