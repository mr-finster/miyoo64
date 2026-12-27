"""overlays.py: the code overlays of a Kirby 64 (USA) ROM, found by our own analysis.

One table in the ROM holds 20 records of nine words (ROM start and end, load address, then the text, data and bss
ranges). The pieces are raw in the ROM, linked for fixed addresses and never relocated; a load is a PI DMA to that
address. Several share an address (eight at 0x801DB1E0), but they call each other directly, so an overlay's functions
are found with the calls and pointers every other piece makes into its range; where that range is shared, such an
address counts only if a function can start there in this overlay."""
import struct

from analyze import Section, Program, discover, at_boundary, plausible_start


def find_overlay_table(rom, end=0x100000):
    """[(rom0, rom1, vram, text_end, bss_end)]: the longest run of consecutive records of the right shape"""
    def entry(o):
        r0, r1, v, t0, t1, d0, d1, b0, b1 = struct.unpack_from(">9I", rom, o)
        ok = (0 < r0 < r1 <= len(rom) and v >> 24 == 0x80 and v == t0 < t1 == d0 <= d1 == b0 <= b1 and r1 - r0 == d1 - v)
        return (r0, r1, v, t1, b1) if ok else None
    best, o = [], 0x1000
    while o < end:
        run = []
        while entry(o):
            run.append(entry(o))
            o += 36
        if len(run) > len(best):
            best = run
        if not run:
            o += 4
    assert len(best) > 1, "no overlay table found"
    return best


def jal_targets(data):
    """every jal target in a text"""
    out = set()
    for (w,) in struct.iter_unpack(">I", data):
        if w >> 26 == 3:
            out.add(0x80000000 | (w & 0x03FFFFFF) << 2)
    return out


def lui_pairs(data):
    """every address a lui and a following addiu to the same register can make (function pointers in code)"""
    out, hi = set(), {}
    for k, (w,) in enumerate(struct.iter_unpack(">I", data)):
        op, rs, rt, imm = w >> 26, w >> 21 & 31, w >> 16 & 31, w & 0xFFFF
        if op == 15:
            hi[rt] = (imm << 16, k)
        elif op == 9 and rs in hi and k - hi[rs][1] < 24:
            out.add((hi[rs][0] + imm - (0x10000 if imm & 0x8000 else 0)) & 0xFFFFFFFF)
    return out


def overlay_funcs(rom, idx, ent, called, pointed):
    """{start: Func} of one overlay. called: jal targets of the other pieces in this range; pointed: addresses that
    code constants and data name in it."""
    r0, r1, v, te, _ = ent

    def run(ents):
        sec = Section("ovl%02d" % idx, v, rom[r0:r1], rom=r0)
        sec.text_end = te
        q = Program(rom, [sec], {"entry": min(ents), "main_entry": min(ents)}, entries=set(ents))
        funcs = discover(q, set(ents))
        return q, {s: f for s, f in funcs.items() if v <= s < te and not f.bad}
    def after_return(a):
        """right behind a jr ra, its delay slot and any padding"""
        while q.word(a - 4) == 0 and q.word(a - 8) == 0:
            a -= 4
        return q.word(a - 8) == 0x03E00008 or (q.word(a - 4) == 0 and q.word(a - 12) == 0x03E00008)
    e0 = v  # two overlays start with a few words of padding
    while rom[r0 + e0 - v:r0 + e0 - v + 4] == bytes(4):
        e0 += 4
    q, of = run({e0})
    ents = {e0}
    # the sure starts first (a prologue, or right behind a return); then what else is named, unless those functions
    # contain it: another overlay's function at the same address, not this one's
    sure = lambda c: after_return(c) or (q.word(c) >> 16 == 0x27BD and q.word(c) & 0x8000)
    tiers = (lambda c: sure(c), lambda c: True)
    cands = {c for c in called if v < c < te and at_boundary(q, c) and q.insn(c).op not in ("?", "nop")}
    cands |= {c for c in pointed if v < c < te and not c & 3 and plausible_start(q, c)}
    for tier in tiers:
        inside = set()
        for s, f in of.items():
            inside |= set(range(s + 4, f.end, 4))
        more = {c for c in cands if tier(c) and c not in ents and c not in inside}
        if more:
            ents |= more
            q, of = run(ents)
    return of, sorted(ents)
