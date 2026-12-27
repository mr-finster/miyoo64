"""overlays.py: the code overlays of a Mega Man 64 (USA) ROM, found by our own analysis.

The game loads its overlays with nusys's overlay call (its address is named in the HLE list as mm64_ovl_load): the
segment is passed by value, nine words (ROM start, ROM end, RAM, text start, text end, data start, data end, bss start,
bss end), the first four in a0-a3 and the rest on the stack. One call site builds the words from constants (a fixed
segment loaded once at boot, right after the main bss); two others index tables of segments in the main data. All the
overlays of one table share one address: the runtime keeps one of them live at a time (hh/hh_ovl.c)."""
import struct
from analyze import Section, Program, discover, at_boundary

SEG_WORDS = 9


def _consts_at(prog, call, back=48):
    """the constants in a0-a3 and in the outgoing stack slots at a jal (its delay slot included): lui/addiu/ori into a
    register and sw of such a register to N(sp), tracked forwards over the instructions before the call"""
    start = call - 4 * back
    regs, stack = {}, {}
    a = start
    while a <= call + 4:
        if a == call:
            a += 4
            continue
        i = prog.insn(a)
        if i is None:
            return {}, {}
        if i.op == "lui":
            regs[i.rt] = (i.uimm << 16) & 0xFFFFFFFF
        elif i.op in ("addiu", "ori") and i.rs in regs:
            regs[i.rt] = (regs[i.rs] + (i.imm if i.op == "addiu" else i.uimm)) & 0xFFFFFFFF
        elif i.op == "addiu" and i.rs == 0:
            regs[i.rt] = i.imm & 0xFFFFFFFF
        elif i.op == "sw" and i.rs == 29:
            if i.rt in regs:
                stack[i.imm] = regs[i.rt]
            else:
                stack.pop(i.imm, None)
        elif i.op in ("jal", "jalr"):
            regs = {}
        else:
            from analyze import _writes
            w = _writes(i)
            if w:
                regs.pop(w, None)
        a += 4
    return regs, stack


def _table_base(prog, call, back=24):
    """a table-driven call: the lui/addiu constant built shortly before the jal that points into the main data"""
    main = prog.sections[0]
    hi = {}
    for a in range(call - 4 * back, call, 4):
        i = prog.insn(a)
        if i is None:
            continue
        if i.op == "lui":
            hi[i.rt] = i.uimm << 16
        elif i.op == "addiu" and i.rs in hi and i.rs == i.rt:
            v = (hi[i.rs] + i.imm) & 0xFFFFFFFF
            if main.code_end <= v < main.end:
                return v
    return None


def _valid(e, romsize):
    rs, re_, ram, ts, te, ds, de, bs, be = e
    return (0 < rs < re_ <= romsize and 0x80000000 <= ram < 0x80800000 and ts == ram and ram < te <= ds <= de <= bs
            <= be < 0x80800000 and re_ - rs == de - ram)


def find_segments(rom, prog, loader):
    """[(table, index, (nine words))]: the fixed segments (table None), then each table's, in table order"""
    main = prog.sections[0]
    out, seen = [], set()
    for a in range(main.vram, main.code_end, 4):
        i = prog.insn(a)
        if not (i and i.op == "jal" and i.target == loader):
            continue
        regs, stack = _consts_at(prog, a)
        e = (regs.get(4), regs.get(5), regs.get(6), regs.get(7), stack.get(16), stack.get(20), stack.get(24),
             stack.get(28), stack.get(32))
        if None not in e and _valid(e, len(rom)):
            if e not in seen:
                seen.add(e)
                out.append((None, 0, e))
            continue
        base = _table_base(prog, a)
        if base is None:
            continue
        k = 0
        while True:
            w = [prog.word(base + 4 * (SEG_WORDS * k + j)) for j in range(SEG_WORDS)]
            if None in w:
                break
            e = tuple(w)
            if not any(e):
                if k < 4:  # unused slots at the start of a table
                    k += 1
                    continue
                break
            if not _valid(e, len(rom)):
                break
            if e not in seen:
                seen.add(e)
                out.append((base, k, e))
            k += 1
    return out


def overlay_program(rom, prog, name, seg, calls_in):
    """main + one overlay segment, analysed together. The overlay's entry point is its first word; its functions are
    found from there, from the pointers to its text and by the sweep of its text (analyze.discover). The calls into its
    range made by the main code and the other overlays (calls_in) are mostly meant for another overlay at the same
    address: one is a start here only where no function found here covers it and it looks like a function start."""
    from analyze import plausible_start
    rs, re_, ram, ts, te = seg[:5]
    sec = Section(name, ram, rom[rs:re_], rom=rs, code_end=te)

    def run(ents):
        q = Program(rom, [prog.sections[0], sec], prog.info, entries=set(prog.entries) | ents)
        q.overlay = sec
        return q, discover(q, ents)
    q, funcs = run({ram})
    of = {s: f for s, f in funcs.items() if ram <= s < te and not f.bad}
    cov = set()
    for f in of.values():
        cov.update(f.insns)
    ext = {c for c in calls_in if ram < c < te and c not in cov and c not in of and plausible_start(q, c)}
    if ext:
        q, funcs = run({ram} | ext)
        of = {s: f for s, f in funcs.items() if ram <= s < te and not f.bad}
    return q, sec, of
