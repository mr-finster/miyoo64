"""overlays.py: the code overlays of a Quest 64 (USA) ROM, found by our own analysis.

The main segment loads everything else with one DMA routine, dma(rom, vram, size) (its address is named in the HLE list
as q64_dma). Its call sites with constant arguments give the segments; those loaded above the main segment's bss whose
first bytes analyse as a function (and which the main code calls into) are code overlays. Several share one address
(0x80100000): the runtime keeps one of them live at a time (hh/hh_ovl.c)."""
import struct
from mips import decode
from analyze import Section, Program, discover, at_boundary, plausible_start


def _const_before(prog, call, reg, back=48):
    """reg's value at a jal (its delay slot included): lui/addiu/ori constants, or a subu of two of them"""
    vals = {}

    def walk(r, a, depth=0):
        lo = 0
        src = r
        b = a
        while b > a - 4 * back:
            i = prog.insn(b)
            if i is None:
                return None
            if i.op in ("addiu", "ori") and i.rt == src:
                if i.rs == 0:
                    return (i.imm if i.op == "addiu" else i.uimm) & 0xFFFFFFFF
                lo += i.imm if i.op == "addiu" else i.uimm
                src = i.rs
            elif i.op == "lui" and i.rt == src:
                return ((i.uimm << 16) + lo) & 0xFFFFFFFF
            elif i.op == "subu" and i.rd == src and depth == 0:
                x, y = walk(i.rs, b - 4, 1), walk(i.rt, b - 4, 1)
                if x is None or y is None:
                    return None
                return (x - y) & 0xFFFFFFFF
            elif i.op not in ("nop", "sw", "sh", "sb", "swc1", "jal") and i.op[0] not in "bc" and \
                    getattr(i, "rd" if i.op in ("addu", "or", "subu", "and", "sll", "srl") else "rt") == src:
                return None
            b -= 4
        return None
    # the delay slot first (it runs before the call), then backwards from the jal
    ds = prog.insn(call + 4)
    if ds and ds.op == "subu" and ds.rd == reg:
        x, y = walk(ds.rs, call - 4, 1), walk(ds.rt, call - 4, 1)
        return None if x is None or y is None else (x - y) & 0xFFFFFFFF
    if ds and ds.op in ("addiu", "ori") and ds.rt == reg and ds.rs == 0:
        return (ds.imm if ds.op == "addiu" else ds.uimm) & 0xFFFFFFFF
    return walk(reg, call - 4)


def dma_sites(prog, dma):
    out = []
    main = prog.sections[0]
    for a in range(main.vram, prog.text_end.get(main.name, main.end), 4):
        i = prog.insn(a)
        if i and i.op == "jal" and i.target == dma:
            out.append((a, _const_before(prog, a, 4), _const_before(prog, a, 5), _const_before(prog, a, 6)))
    return out


def find_overlays(rom, prog, dma):
    """[(rom, vram, size)] of the code overlays, in ROM order"""
    bss_end = prog.info["main_bss"][1]
    calls_in = set()
    for f in prog.funcs.values():
        for c in f.calls:
            if c >= bss_end:
                calls_in.add(c)
    seen, out = set(), []
    for site, r, v, n in dma_sites(prog, dma):
        if None in (r, v, n) or v < bss_end or (r, v) in seen or not (0 < n < 0x200000) or r + n > len(rom):
            continue
        seen.add((r, v))
        if not any(v <= c < v + n for c in calls_in):
            continue  # data: nothing in main calls into it
        sec = Section("probe", v, rom[r:r + n], rom=r)
        q = Program(rom, [prog.sections[0], sec], prog.info, entries=[v])
        if plausible_start(q, v):
            out.append((r, v, n))
    return sorted(out)


def overlay_program(rom, prog, idx, r, v, n):
    """main + one overlay, analysed together; the overlay's entry points are its first word and the main code's calls
    into its range that start right after a function's end there"""
    sec = Section("ovl%d" % idx, v, rom[r:r + n], rom=r)
    q = Program(rom, [prog.sections[0], sec], prog.info, entries=set(prog.entries) | {v})
    ents = {v}
    for f in prog.funcs.values():
        for c in f.calls:
            if v < c < v + n and at_boundary(q, c):
                i = q.insn(c)
                if i is not None and i.op not in ("?", "nop"):
                    ents.add(c)
    q.entries |= ents
    funcs = discover(q, ents)
    of = {s: f for s, f in funcs.items() if v <= s < v + n}
    # the main code's calls into this range meant for another overlay are not starts here: drop one that the overlay
    # itself never calls and that lies inside one of its functions (that function's code)
    own_calls = set()
    for f in of.values():
        own_calls |= f.calls | f.tails
    for s in sorted(of):
        if s in ents or s in own_calls:
            continue
        if any(t != s and s in g.insns for t, g in of.items()):
            del of[s]
    return q, sec, of
