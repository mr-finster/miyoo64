"""analyze.py: the code of a Wave Race 64 (USA) ROM, found by our own analysis -- no symbols, no decompilation.

Sections:
  main      the code IPL3 runs, raw in the ROM: ROM 0x1000 at the header's entry point, up to the bss the entry clears
  overlays  code DMAed by the main segment over one shared address (overlays.py); each is analysed with main
Functions: recursive descent from the two entry points along jal targets, branches and jump tables, then words
(code constants and data) that point at code not yet covered and look like a function start, until nothing new.
"""
import struct

from mips import decode, BRANCHES, LIKELY


class Section:
    def __init__(self, name, vram, data, rom=None):
        self.name, self.vram, self.data, self.rom = name, vram, data, rom
        self.end = vram + len(data)

    def word(self, a):
        return struct.unpack_from(">I", self.data, a - self.vram)[0]


def be32(b, o):
    return struct.unpack_from(">I", b, o)[0]


def load_sections(rom):
    """Wave Race 64 (USA): the main code segment is raw in the ROM. The header's entry point is IPL3's copy of ROM 0x1000;
    the entry clears the bss and jumps to the main entry. The overlays are found from the main code's calls to its
    DMA routine (overlays.find_overlays); they are analysed one at a time with the main segment (overlay_program)."""
    entry = be32(rom, 8)
    # entry: lui t0,%hi(bss); lui t1,%hi(size); addiu t0..; ori t1..; ...; lui t2,%hi(main); addiu t2..; jr t2
    from mips import decode as _d
    ins = [_d(be32(rom, 0x1000 + 4 * k), entry + 4 * k) for k in range(16)]
    hi, lo = {}, {}
    main_entry = bss0 = bsssz = None
    for i in ins:
        if i.op == "lui":
            hi[i.rt] = i.uimm << 16
        elif i.op in ("addiu", "ori") and i.rs in hi and i.rs == i.rt:
            hi[i.rt] = (hi[i.rt] + (i.imm if i.op == "addiu" else i.uimm)) & 0xFFFFFFFF
        elif i.op == "jr":
            main_entry = hi[i.rs]
            break
    bss0, bsssz = hi[8], hi[9]
    assert main_entry and bss0 > entry, "unexpected entry code"
    size = bss0 - entry
    main = Section("main", entry, rom[0x1000:0x1000 + size], rom=0x1000)
    return [main], {"entry": entry, "main_entry": main_entry, "main_bss": (bss0, bss0 + bsssz), "main_rom": 0x1000}


class Program:
    def __init__(self, rom, sections=None, info=None, entries=None):
        self.rom = rom
        if sections is None:
            self.sections, self.info = load_sections(rom)
        else:
            self.sections, self.info = sections, info
        self.entries = set(entries) if entries is not None else {self.info["entry"], self.info["main_entry"]}
        self.funcs = {}       # start -> Func
        self.covered = {}     # insn addr -> func start

    def foreign(self, caller, c):
        """a call from the static code into the shared overlay range that is not an entry of this overlay: another's"""
        o = getattr(self, "overlay", None)
        return o is not None and o.vram <= c < o.end and not (o.vram <= caller < o.end) and c not in self.entries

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
    """KMC gcc switch: sltiu t,i,N; beqz t,dflt; sll i,i,2; [lui at,%hi(T); addiu..] addu at,at,i; lw r,%lo(T)(at); jr r"""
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
    """KMC gcc lays functions end to end, IDO pads them with nops: a function starts right after another's last jump
    and its delay slot (and any padding)"""
    while prog.word(a - 4) == 0 and prog.word(a - 8) is not None and prog.word(a - 8) != 0:
        # IDO pads a function's end with nops: step back over them to the last jump and its delay slot
        q = prog.insn(a - 8)
        if q is not None and (q.op in ("jr", "j", "eret") or (q.op == "beq" and q.rs == 0 and q.rt == 0)):
            break
        a -= 4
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
    known = set(prog.entries) | set(extra)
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
                if c not in known and not prog.foreign(s, c):
                    known.add(c)
                    pending.append(c)
        # re-run functions whose j targets became known functions (tail calls)
        covered = {}
        for f in funcs.values():
            for a in f.insns:
                covered.setdefault(a, f.start)
        if not hasattr(prog, "text_hi"):
            prog.text_hi = {}
            for sec in prog.sections:
                cov = [a for a in covered if sec.vram <= a < sec.end]
                prog.text_hi[sec.name] = getattr(sec, "text_end", None) or (max(cov) + 4 if cov else sec.vram)
        cands = set()
        for f in funcs.values():
            for v in lui_constants(prog, f):
                cands.add(v)
        for s in prog.sections:
            for o in range(0, len(s.data) - 3, 4):
                cands.add(be32(s.data, o))
        tbl = set()  # jump-table targets are code inside a function, never a start
        for f in funcs.values():
            for t in f.tables.values():
                tbl.update(t)
        new = [c for c in cands if c not in tbl and c & 3 == 0 and prog.sec(c) and c < prog.text_hi[prog.sec(c).name] and c not in covered and c not in known
               and plausible_start(prog, c)]
        if not new:
            break
        for c in new:
            known.add(c)
            pending.append(c)
    # candidate starts (not jal/entry targets) that fall inside another function's code are not functions
    called = set(prog.entries) | set(extra)
    for f in funcs.values():
        called |= {c for c in f.calls if not prog.foreign(f.start, c)}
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
        hi = max([a for a in cov if sec.vram <= a < sec.end] or [sec.vram])
        # code that nothing we saw reaches can sit after the last reached function (IDO links the libraries' unused
        # objects too): the text runs on while a jr ra follows within 4 KB, up to the last one's delay slot
        b = hi
        while b < sec.end:
            nxt = next((x for x in range(b + 4, min(sec.end - 4, b + 0x1000), 4) if prog.word(x) == 0x03E00008), None)
            if nxt is None:
                break
            b = nxt
        hi = max(hi, b + 4)
        if getattr(sec, "text_end", None):
            hi = min(hi, sec.text_end - 4)
        prog.text_end = getattr(prog, "text_end", {})
        prog.text_end[sec.name] = hi + 4
        a = sec.vram
        while a < hi:
            if a in cov or not prog.word(a):
                a += 4
                continue
            f = analyze_func(prog, a, set(funcs))
            # it may cover a start that only a pointer-like word gave (a jump-table entry of this very function):
            # that start goes
            weak = [s for s in funcs if s not in called and s in f.insns]
            wcov = set()
            for s in weak:
                wcov.update(funcs[s].insns)
            ok = not f.bad and not ((set(f.insns) & cov) - wcov) and max(f.insns) <= hi + 8
            if ok:
                for s in weak:
                    del funcs[s]
                funcs[a] = f
                cov.update(f.insns)
                a = max(f.insns) + 4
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
    pending = [c for f in list(funcs.values()) for c in f.calls if c not in funcs and prog.sec(c) and not prog.foreign(f.start, c)]
    while pending:
        c = pending.pop()
        if c in funcs:
            continue
        f = analyze_func(prog, c, set(funcs))
        funcs[c] = f
        called.add(c)
        pending += [x for x in f.calls if x not in funcs and prog.sec(x) and not prog.foreign(f.start, x)]
    for f in funcs.values():
        called |= {c for c in f.calls if not prog.foreign(f.start, c)}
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
