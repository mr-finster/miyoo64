"""analyze.py: the code of a Cruis'n USA (USA, Rev 2) ROM, found by our own analysis -- no symbols, no decompilation.

Sections, all uncompressed:
  main   ROM 0x1000 at the header's entry point, up to the first overlay
  ovl1.. the overlays, from the game's own table in main (six words each: ROM start, ROM end, RAM start, RAM end, bss
         start, bss end). Three of them share one address, so each is analysed on its own with main beside it.
Functions: recursive descent from the entry point along jal targets, branches and jump tables, then words (code
constants and data) that point at code not yet covered and look like a function start, until nothing new; then a linear
sweep of the gaps. Adapted from dr-mario-64/tools/drmrecomp.
"""
import struct

from mips import decode, BRANCHES, LIKELY

ENTRY = 0x80100000
BOOT = 0x80100050  # where the entry point, its bss cleared, jumps through a register
MAIN_TEXT_END = 0x8012F520
OVL_TABLE = 0x331D0  # ROM
OVERLAYS = 4


class Section:
    def __init__(self, name, vram, data, rom=None):
        self.name, self.vram, self.data, self.rom = name, vram, data, rom
        self.end = vram + len(data)
        # the code ends at the last jr ra and its delay slot (main has RSP code and data after its own: MAIN_TEXT_END)
        jr = [o for o in range(0, len(data) - 7, 4) if data[o:o + 4] == b"\x03\xe0\x00\x08"]
        self.text_hi = MAIN_TEXT_END if name == "main" else vram + jr[-1] + 8

    def word(self, a):
        return struct.unpack_from(">I", self.data, a - self.vram)[0]


def be32(b, o):
    return struct.unpack_from(">I", b, o)[0]


def load_sections(rom):
    """main, then the overlays in the table's order"""
    entry = be32(rom, 8)
    assert entry == ENTRY, "unexpected entry point"
    ovl = []
    for k in range(OVERLAYS):
        r0, r1, v0, v1, b0, b1 = struct.unpack_from(">6I", rom, OVL_TABLE + 24 * k)
        assert r0 < r1 and v0 <= b0 <= b1, "unexpected overlay table"
        ovl.append(Section("ovl%d" % (k + 1), v0, rom[r0:r1], rom=r0))
    first = min(s.rom for s in ovl)
    return [Section("main", entry, rom[0x1000:first], rom=0x1000)] + ovl


class Program:
    """main and the overlays that can be loaded together"""
    def __init__(self, sections):
        self.sections = sections
        self.info = {"entry": ENTRY, "main_entry": BOOT}

    def sec(self, a):
        for s in self.sections:
            if s.vram <= a < s.end:
                return s
        return None

    def word(self, a):
        s = self.sec(a)
        return s.word(a) if s and a + 4 <= s.end else None

    def insn(self, a):
        w = self.word(a)
        return None if w is None else decode(w, a)


class Func:
    def __init__(self, start):
        self.start = start
        self.insns = {}        # addr -> Insn (reachable)
        self.labels = set()    # branch / jump-table targets
        self.calls = set()
        self.tails = set()     # j to another function's start
        self.tables = {}       # jr addr -> list of targets
        self.indirect = set()  # jr addrs that are calls through a register (tail calls)
        self.uses64 = False
        self.bad = None

    @property
    def end(self):
        return max(self.insns) + 4 if self.insns else self.start


D64 = {"dsllv", "dsrlv", "dsrav", "dmult", "dmultu", "ddiv", "ddivu", "dadd", "daddu", "dsub", "dsubu", "dsll", "dsrl",
       "dsra", "dsll32", "dsrl32", "dsra32", "daddi", "daddiu", "ld", "sd", "ldl", "ldr", "sdl", "sdr", "lwu", "dmfc1",
       "dmtc1", "lld", "scd", "dmfc0", "dmtc0"}


def _reg_const(prog, f, reg, a, limit=400):
    """the constant last put in reg before a (lui / lui+addiu / lui+ori), scanning back linearly"""
    lo = None
    src = reg
    k = 0
    while k < limit and a >= f.start:
        i = prog.insn(a)
        if i is None:
            return None
        if i.op in ("addiu", "ori") and i.rt == src and lo is None:
            lo = i.imm if i.op == "addiu" else i.uimm
            src = i.rs
        elif i.op == "lui" and i.rt == src:
            return ((i.uimm << 16) + (lo or 0)) & 0xFFFFFFFF
        elif i.op not in ("nop",) and _writes(i) == src:
            return None
        a -= 4
        k += 1
    return None


def _writes(i):
    if i.op in ("sw", "sh", "sb", "swc1", "sdc1", "sd", "swl", "swr", "beq", "bne", "j", "jr", "jal", "mtc1", "nop",
                "mult", "multu", "div", "divu", "cache", "sync", "break"):
        return None
    if i.op in ("addu", "subu", "and", "or", "xor", "nor", "slt", "sltu", "sll", "srl", "sra", "sllv", "srlv", "srav",
                "mfhi", "mflo", "add", "sub", "jalr"):
        return i.rd
    return i.rt


def find_table(prog, f, jr):
    """IDO switch: sltiu t,i,N; beqz t,dflt; sll i,i,2; [lui at,%hi(T); addiu..] addu at,at,i; lw r,%lo(T)(at); jr r"""
    reg = jr.rs
    a = jr.pc - 4
    for _ in range(12):
        i = prog.insn(a)
        if i is None or a < f.start:
            break
        if i.op == "lw" and i.rt == reg:
            lo, base = i.imm, i.rs
            b = a - 4
            for _ in range(12):
                j = prog.insn(b)
                if j is None or b < f.start:
                    break
                if j.op == "addu" and j.rd == base:
                    for r in (j.rs, j.rt):
                        c = _reg_const(prog, f, r, b - 4)
                        if c is not None and prog.sec((c + lo) & 0xFFFFFFFF):
                            return (c + lo) & 0xFFFFFFFF, None
                    break
                if j.op == "lui" and j.rt == base:
                    return ((j.uimm << 16) + lo) & 0xFFFFFFFF, None
                b -= 4
            break
        a -= 4
    return None, None


def table_count(prog, f, jr):
    a = jr.pc - 4
    for _ in range(20):
        i = prog.insn(a)
        if i is None:
            break
        if i.op == "sltiu" and i.imm > 0:
            return i.imm
        a -= 4
    return None


def analyze_func(prog, start, known):
    f = Func(start)
    work = [start]
    while work:
        a = work.pop()
        while True:
            if a in f.insns:
                break
            i = prog.insn(a)
            if i is None or i.op == "?":
                f.bad = "undecodable at %08X" % a
                return f
            f.insns[a] = i
            if i.op in D64:
                f.uses64 = True
            op = i.op
            if op in BRANCHES:
                ds = prog.insn(a + 4)
                f.insns[a + 4] = ds
                t = i.branch_target()
                f.labels.add(t)
                work.append(t)
                if op.endswith("al") and op in ("bltzal", "bgezal", "bltzall", "bgezall"):
                    pass
                if op == "beq" and i.rs == 0 and i.rt == 0:  # b: unconditional
                    break
                if op == "bgez" and i.rs == 0:
                    break
                a += 8
                f.labels.add(a)  # the fall-through after a likely branch's skipped slot
                continue
            if op == "j":
                f.insns[a + 4] = prog.insn(a + 4)
                t = i.target
                if t in known and t != start:
                    f.tails.add(t)  # tail call
                else:
                    f.labels.add(t)
                    work.append(t)
                break
            if op == "jal":
                f.calls.add(i.target)
                f.insns[a + 4] = prog.insn(a + 4)
                a += 8
                continue
            if op == "jalr":
                f.insns[a + 4] = prog.insn(a + 4)
                a += 8
                continue
            if op == "jr":
                f.insns[a + 4] = prog.insn(a + 4)
                if i.rs == 31:
                    break
                tbl, _ = find_table(prog, f, i)
                if tbl is not None and prog.sec(tbl):
                    n = table_count(prog, f, i)
                    targets = []
                    k = 0
                    while True:
                        w = prog.word(tbl + 4 * k)
                        if w is None:
                            break
                        if n is not None:
                            if k >= n:
                                break
                        elif not (start <= w < start + 0x4000 and w & 3 == 0) or k > 512:
                            break
                        targets.append(w)
                        k += 1
                    f.tables[a] = targets
                    for t in targets:
                        f.labels.add(t)
                        work.append(t)
                else:
                    f.indirect.add(a)
                break
            if op == "eret":
                break
            a += 4
    return f


def lui_constants(prog, f):
    """addresses built by lui + addiu/ori (or lui + load/store offset) inside a function"""
    out = set()
    hi = {}
    for a in sorted(f.insns):
        i = f.insns[a]
        if i.op == "lui":
            hi[i.rt] = i.uimm << 16
        elif i.op in ("addiu", "ori") and i.rs in hi:
            v = (hi[i.rs] + (i.imm if i.op == "addiu" else i.uimm)) & 0xFFFFFFFF
            out.add(v)
    return out


def at_boundary(prog, a):
    """the compiler lays functions end to end: a function starts right after another's last jump and its delay slot
    (or after zero padding)"""
    p8, p4 = prog.insn(a - 8), prog.word(a - 4)
    if p8 is None:
        return True
    if p8.op == "jr" and p8.rs == 31:
        return True
    if p8.op in ("j", "eret") or (p8.op == "beq" and p8.rs == 0 and p8.rt == 0):
        return True
    if p4 == 0 and prog.word(a - 8) == 0:
        return True
    return False


def opens_frame(prog, a):
    i = prog.insn(a)
    if i.op != "addiu" or i.rs != 29 or i.rt != 29 or i.imm >= 0:
        return False
    a -= 4
    while prog.word(a) == 0:
        a -= 4
    for b in (a - 4, a):  # the jr's delay slot may itself be the nop skipped above
        j = prog.insn(b)
        if j is None or (j.op == "jr" and j.rs == 31):
            return True
    return False


def plausible_start(prog, a):
    if not at_boundary(prog, a):
        return False
    i = prog.insn(a)
    if i is None or i.op in ("?", "nop"):
        return False
    if i.op == "addiu" and i.rs == 29 and i.rt == 29 and i.imm < 0:
        return True
    # a leaf: decodes cleanly up to a jr ra within 64 instructions
    for k in range(64):
        j = prog.insn(a + 4 * k)
        if j is None or j.op == "?":
            return False
        if j.op == "jr" and j.rs == 31:
            return True
        if j.op in ("j", "eret"):
            return True
    return False


def discover(prog, extra=()):
    known = {prog.info["entry"], prog.info["main_entry"]} | set(extra)
    funcs = {}
    pending = list(known)
    while True:
        while pending:
            s = pending.pop()
            if s in funcs:
                continue
            f = analyze_func(prog, s, known)
            funcs[s] = f
            for c in f.calls:
                if c not in known:
                    known.add(c)
                    pending.append(c)
        # re-run functions whose j targets became known functions (tail calls)
        covered = {}
        for f in funcs.values():
            for a in f.insns:
                covered.setdefault(a, f.start)
        prog.text_hi = {sec.name: sec.text_hi for sec in prog.sections}
        # first the starts that need no pointer to be sure of: a stack frame opened right after a jr ra (a switch's case
        # labels, which the data's jump tables point at, are then inside a known function)
        new = [a for sec in prog.sections for a in range(sec.vram, sec.text_hi, 4)
               if a not in covered and a not in known and opens_frame(prog, a)]
        if new:
            known.update(new)
            pending.extend(new)
            continue
        cands = set()
        for f in funcs.values():
            for v in lui_constants(prog, f):
                cands.add(v)
        for s in prog.sections:
            for o in range(0, len(s.data) - 3, 4):
                cands.add(be32(s.data, o))
        new = [c for c in cands if c & 3 == 0 and prog.sec(c) and c < prog.text_hi[prog.sec(c).name] and c not in covered and c not in known
               and plausible_start(prog, c)]
        if not new:
            break
        for c in new:
            known.add(c)
            pending.append(c)
    # candidate starts (not jal/entry targets) that fall inside another function's code are not functions
    called = {prog.info["entry"], prog.info["main_entry"]} | set(extra)
    for f in funcs.values():
        called |= f.calls
    owner = {}
    for s in sorted(funcs):
        if s in called:
            for a in funcs[s].insns:
                owner.setdefault(a, s)
    for s in sorted(funcs):
        if s in called:
            continue
        if s in owner:
            del funcs[s]
            continue
        for a in funcs[s].insns:
            owner.setdefault(a, s)
    # a candidate after a function with an unresolved jr (a jump table we could not read) and before the next called
    # function is that table's target, not a function: the whole range goes to the function (N64Recomp reads the table)
    starts = sorted(funcs)
    for k, s in enumerate(starts):
        if s not in funcs or not funcs[s].indirect:
            continue
        for c in starts[k + 1:]:
            if c in called:
                break
            if c in funcs:
                del funcs[c]
    # linear sweep of what is left inside the text: dead code and functions only reached through pointers we did not
    # see. Each gap is cut after every jr ra + delay slot; a piece that decodes cleanly becomes a function.
    cov = set()
    for f in funcs.values():
        cov.update(f.insns)
    for sec in prog.sections:
        hi = sec.text_hi
        a = sec.vram
        while a < hi:
            if a in cov or not prog.word(a):
                a += 4
                continue
            f = analyze_func(prog, a, set(funcs))
            # an entry of a few instructions that jumps into the body of the function after it (0x80115580) counts too
            shared = [x for x in f.insns if x in cov]
            jumps_in = shared and any(i.op == "j" and i.target in cov and i.pc < min(shared) for i in f.insns.values()) \
                and at_boundary(prog, a)
            ok = not f.bad and (not shared or jumps_in) and max(f.insns) <= hi + 8
            if ok:
                funcs[a] = f
                a = max(x for x in f.insns if not shared or x < min(shared)) + 4
                called.update([f.start] if shared else [])
                cov.update(f.insns)
            else:
                # skip to after the next jr ra + delay slot
                b = a
                while b < hi:
                    i = prog.insn(b)
                    b += 4
                    if i and i.op == "jr" and i.rs == 31:
                        b += 4
                        break
                a = b
    # calls made by the swept functions: their targets are functions too
    pending = [c for f in list(funcs.values()) for c in f.calls if c not in funcs and prog.sec(c)]
    while pending:
        c = pending.pop()
        if c in funcs:
            continue
        f = analyze_func(prog, c, set(funcs))
        funcs[c] = f
        called.add(c)
        pending += [x for x in f.calls if x not in funcs and prog.sec(x)]
    for f in funcs.values():
        called |= f.calls
    # a start inside another function's reachable span that nothing calls is that function's code
    for s in sorted(funcs):
        if s not in funcs:
            continue
        hi = funcs[s].end
        for t in [t for t in funcs if s < t < hi and t not in called]:
            del funcs[t]
    # functions whose tail calls went to starts that are gone: their code again, the jump now inside
    for _ in range(4):
        redo = [s for s, f in funcs.items() if f.tails - set(funcs)]
        if not redo:
            break
        for s in redo:
            funcs[s] = analyze_func(prog, s, set(funcs))
    prog.called = called
    prog.funcs = funcs
    return funcs
