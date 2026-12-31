#!/usr/bin/env python3
"""gen_syms.py <rom.z64> <racer_us_hle.txt> <outdir>

A Star Wars Episode I: Racer (USA) ROM + our own analysis of it (analyze.py) -> what N64Recomp and the runtime need, in
<outdir>. Everything written is made from the player's ROM: it stays in the build tree, never in git or a zip.
  racer.syms.toml    the functions; the libultra functions the runtime replaces are named hle_*, the rest of
                     libultra's kernel and drivers stub_<addr> (they stop with a message if the game ever calls one)
  racer.recomp.toml  N64Recomp's configuration, with the waits' hooks
  racer_functable.c  the functions by section
  racer_hle.h, racer_layout.h"""
import hashlib, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Program, discover, load_sections, BOOT, ENTRY
from mips import decode

SHA1 = "3542d5597c8a56ea8f5c63bceae97a24c4c08d58"
ROM, HLE, OUT = sys.argv[1:4]
rom = open(ROM, "rb").read()
if hashlib.sha1(rom).hexdigest() != SHA1:
    sys.exit("not Star Wars Episode I: Racer (USA), .z64")
names = {}
for line in open(HLE):
    line = line.split("#")[0].split()
    if len(line) == 2:
        names[int(line[1], 16)] = line[0]
EXCEPTIONS = range(0x8008CB00, 0x8008D408)  # libultra's exception handler and thread dispatcher, hand-written
LIBULTRA = 0x80087CB0  # the first of libultra's functions
# branches that wait in place for an interrupt or another thread: section, address, the instruction there (checked), its
# condition. None: the game is one thread that polls its message queues.
WAITS = []

# instructions changed: section, address, the instruction there (checked), the new one
# the game's own reads of the depth buffer: section, address, the instruction there (checked), the register with the pixel's address
ZREADS = [("main", a, 0x94400000 | t << 16, 2) for a, t in ((0x8000F6F4, 14), (0x8000F750, 25), (0x8000F7B0, 24),
          (0x8000F810, 15), (0x8000F8C0, 14), (0x8000F8F8, 24), (0x8000F974, 24), (0x8000F9EC, 24))] \
    + [("main", 0x800112F0, 0x94A40000, 5)]
# where the game has read the time for its next step (0x80081360, in seconds, the register it is in): the picture halfway takes time of the frame's,
# which the step must not see (hh_racer.c)
CLOCKS = [("main", 0x80081448, 0x3C058012, 0)]
PATCHES = [
    ("main", 0x80000480, 0xADC00024, 0),  # the start turns the picture off in the video registers themselves
    # The game mixes a piece of sound every 48.8 ms, 1088 samples at the least (49.3 ms at 22050 a second), so the queue fills
    # up and every few seconds a piece is thrown away. At the least 1040 here: the size then follows what is still queued.
    ("main", 0x800070EC, 0x244BFFF0, 0x244BFFC0)]

sections = load_sections(rom)
main = sections[0]
p = Program(sections)
fs = discover(p, [a for a in names])
found = {s.name: {a: f for a, f in fs.items() if s.vram <= a < s.end} for s in sections}


def kernel(s, a, end):
    """hardware registers or COP0 beyond Status: libultra's own business"""
    if a in EXCEPTIONS:
        return True
    for i in (decode(s.word(x), x) for x in range(a, end, 4)):
        if i.op in ("eret", "tlbwi", "tlbwr", "tlbr", "tlbp", "cache") or (i.op in ("mfc0", "mtc0") and i.rd != 12):
            return True
        if i.op == "lui" and 0xA400 <= i.uimm <= 0xA4FF:
            return True
    return False


os.makedirs(OUT, exist_ok=True)
toml, table, tops, ignored, provided, hooks, count = [], [], [], [], {}, [], 0
for k, s in enumerate(sections):
    toml.append('[[section]]\nname = "%s"\nrom = 0x%X\nvram = 0x%08X\nsize = 0x%X\nfunctions = [' % (s.name, s.rom, s.vram, len(s.data)))
    starts, ents = sorted(found[s.name]), []
    for j, a in enumerate(starts):
        end = starts[j + 1] if j + 1 < len(starts) else s.text_hi
        fend = found[s.name][a].end
        end = max(end, fend)
        if any(decode(s.word(x), x).op == "?" for x in range(fend, end, 4)):  # no code between the two (a tag of the linker's)
            end = fend
        n = names.get(a) if s is main else None
        if n is None:
            n = "func_%08X" % a
            if s is main and a >= LIBULTRA and kernel(s, a, end):
                n = "stub_%08X" % a
            elif a != BOOT and kernel(s, a, end):
                sys.exit("%s: the game touches the hardware itself" % n)
        if n.startswith(("hle_", "stub_")):
            provided[n] = a
            ignored.append(n)
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (n, a, end - a))
        ents.append("    { 0x%08Xu, %s }," % (a, n))
        count += 1
        for sec, at, word, cond in WAITS:
            if s.name == sec and a <= at < end:
                if s.word(at) != word:
                    sys.exit("unexpected instruction at %08X" % at)
                hooks.append('[[patches.hook]]\nfunc = "%s"\nbefore_vram = 0x%08X\ntext = "if (%s) hhSpinWait();"\n' % (n, at, cond))
        for sec, at, word, reg in ZREADS:
            if s.name == sec and a <= at < end:
                if s.word(at) != word:
                    sys.exit("unexpected instruction at %08X" % at)
                hooks.append('[[patches.hook]]\nfunc = "%s"\nbefore_vram = 0x%08X\ntext = "hh_zread((uint32_t)ctx->r%d);"\n' % (n, at, reg))
        for sec, at, word, reg in CLOCKS:
            if s.name == sec and a <= at < end:
                if s.word(at) != word:
                    sys.exit("unexpected instruction at %08X" % at)
                hooks.append('[[patches.hook]]\nfunc = "%s"\nbefore_vram = 0x%08X\ntext = "hh_step_clock(&ctx->f%d.d);"\n' % (n, at, reg))
        for sec, at, word, new in PATCHES:
            if s.name == sec and a <= at < end:
                if s.word(at) != word:
                    sys.exit("unexpected instruction at %08X" % at)
                hooks.append('[[patches.instruction]]\nfunc = "%s"\nvram = 0x%08X\nvalue = 0x%08X\n' % (n, at, new))
    toml.append("]\n")
    table.append("static const struct hh_func_ent sec%d[] = {\n%s\n};" % (k, "\n".join(ents)))
    tops.append("    { 0x%Xu, 0x%08Xu, 0x%Xu, sec%d, %d }, /* %s */" % (s.rom, s.vram, len(s.data), k, len(ents), s.name))
gone = set(names) - set(found["main"])
if gone:
    sys.exit("no function at " + " ".join("%08X" % a for a in sorted(gone)))

w = lambda n, t: open(os.path.join(OUT, n), "w", newline="\n").write(t)
w("racer.syms.toml", "\n".join(toml))
w("racer.recomp.toml", '''[input]
symbols_file_path = "racer.syms.toml"
rom_file_path = "%s"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"racer_hle.h\\""
functions_per_output_file = 40
%s
[patches]
ignored = [ %s ]

%s''' % ("../rom.z64", "trace_mode = true\n" if os.environ.get("RACER_TRACE") == "1" else "",
         ", ".join('"%s"' % x for x in ignored), "\n".join(hooks)))
w("racer_functable.c", '/* made by gen_syms.py (addresses only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "racer_hle.h"\n#include "racer_layout.h"\n'
  + "".join("void %s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n" % (n, a) for n, a in provided.items() if n.startswith("stub_"))
  + "\n".join(table) + "\nconst struct hh_section hh_sections[] = {\n" + "\n".join(tops) + "\n};\nconst unsigned hh_section_count = RACER_SECTIONS;\n")
w("racer_hle.h", "/* made by gen_syms.py: what the runtime provides */\n#pragma once\n#include <stdint.h>\n"
  "void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\nvoid hhSpinWait(void);\nvoid hh_zread(uint32_t addr);\nvoid hh_step_clock(double *seconds);\n"
  "struct hh_func_ent { uint32_t vram; recomp_func_t *fn; };\n"
  "struct hh_section { uint32_t rom, vram, size; const struct hh_func_ent *funcs; unsigned count; };\n"
  + "".join("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n for n in provided))
w("racer_layout.h", "/* made by gen_syms.py */\n#define RACER_ENTRY 0x%08Xu\n#define RACER_SECTIONS %d\n" % (ENTRY, len(sections)))
print("gen_syms: %d functions, %d sections, %d replaced, %d stubs" % (count, len(sections),
      sum(n.startswith("hle_") for n in provided), sum(n.startswith("stub_") for n in provided)))
