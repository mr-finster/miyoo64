#!/usr/bin/env python3
"""gen_syms.py <rom.z64> <sfrush_us_hle.txt> <outdir>

A San Francisco Rush: Extreme Racing (USA) ROM + our own analysis of it (analyze.py) -> what N64Recomp and the runtime need, in
<outdir>. Everything written is made from the player's ROM: it stays in the build tree, never in git or a zip.
  image.z64          the ROM with its packed section unpacked behind it (N64Recomp reads the code from it)
  sfrush.syms.toml    the functions by section; the libultra functions the runtime replaces are named hle_*, the rest of
                     libultra's kernel and drivers stub_<addr> (they stop with a message if the game ever calls one)
  sfrush.recomp.toml  N64Recomp's configuration, with the waits' hooks
  sfrush_functable.c  the functions by section
  sfrush_hle.h, sfrush_layout.h"""
import hashlib, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Program, discover, load_sections, make_image, ENTRY
from mips import decode

SHA1 = "cc62539cb30b180c3c7e0aa927786ed061d8d9ab"
ROM, HLE, OUT = sys.argv[1:4]
rom = open(ROM, "rb").read()
if hashlib.sha1(rom).hexdigest() != SHA1:
    sys.exit("not San Francisco Rush: Extreme Racing (USA), .z64")
names = {}
for line in open(HLE):
    line = line.split("#")[0].split()
    if len(line) == 2:
        names[int(line[1], 16)] = line[0]
EXCEPTIONS = range(0x8000D940, 0x8000E250)  # libultra's exception handler and thread dispatcher, hand-written
LIBULTRA = 0x80003E20  # osInitialize, the first of libultra's functions
# branches that wait in place for an interrupt or another thread: section, address, the instruction there (checked), its condition
WAITS = [("game", 0x800AA060, 0x5720FFFF, "ctx->r25 != 0"), ("game", 0x800AA8EC, 0x55E0FFFF, "ctx->r15 != 0"),
         ("game", 0x800AB26C, 0x55E0FFFF, "ctx->r15 != 0"), ("game", 0x800AE6E0, 0x5720FFFF, "ctx->r25 != 0"),
         ("game", 0x800AED7C, 0x55E0FFFF, "ctx->r15 != 0"), ("game", 0x800B5140, 0x5700FFFF, "ctx->r24 != 0"),
         ("game", 0x80075ABC, 0x1000FFFF, "1"), ("game", 0x800BD824, 0x1000FFFF, "1")]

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
open(os.path.join(OUT, "image.z64"), "wb").write(make_image(rom, sections))
toml, table, tops, ignored, provided, hooks, count = [], [], [], [], {}, [], 0
for k, s in enumerate(sections):
    toml.append('[[section]]\nname = "%s"\nrom = 0x%X\nvram = 0x%08X\nsize = 0x%X\nfunctions = [' % (s.name, s.rom, s.vram, len(s.data)))
    starts, ents = sorted(found[s.name]), []
    for j, a in enumerate(starts):
        end = starts[j + 1] if j + 1 < len(starts) else s.text_hi
        end = max(end, found[s.name][a].end)
        n = names.get(a) if s is main else None
        if n is None:
            n = "func_%08X" % a
            if s is main and a >= LIBULTRA and kernel(s, a, end):
                n = "stub_%08X" % a
            elif kernel(s, a, end):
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
    toml.append("]\n")
    table.append("static const struct hh_func_ent sec%d[] = {\n%s\n};" % (k, "\n".join(ents)))
    tops.append("    { 0x%Xu, 0x%08Xu, 0x%Xu, sec%d, %d }, /* %s */" % (s.rom, s.vram, len(s.data), k, len(ents), s.name))
gone = set(names) - set(found["main"])
if gone:
    sys.exit("no function at " + " ".join("%08X" % a for a in sorted(gone)))

w = lambda n, t: open(os.path.join(OUT, n), "w", newline="\n").write(t)
w("sfrush.syms.toml", "\n".join(toml))
w("sfrush.recomp.toml", '''[input]
symbols_file_path = "sfrush.syms.toml"
rom_file_path = "%s"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"sfrush_hle.h\\""
functions_per_output_file = 40
%s
[patches]
ignored = [ %s ]

%s''' % ("image.z64", "trace_mode = true\n" if os.environ.get("SFRUSH_TRACE") == "1" else "",
         ", ".join('"%s"' % x for x in ignored), "\n".join(hooks)))
w("sfrush_functable.c", '/* made by gen_syms.py (addresses only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "sfrush_hle.h"\n#include "sfrush_layout.h"\n'
  + "".join("void %s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n" % (n, a) for n, a in provided.items() if n.startswith("stub_"))
  + "\n".join(table) + "\nconst struct hh_section hh_sections[] = {\n" + "\n".join(tops) + "\n};\nconst unsigned hh_section_count = SFRUSH_SECTIONS;\n")
w("sfrush_hle.h", "/* made by gen_syms.py: what the runtime provides */\n#pragma once\n#include <stdint.h>\n"
  "void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\nvoid hhSpinWait(void);\n"
  "struct hh_func_ent { uint32_t vram; recomp_func_t *fn; };\n"
  "struct hh_section { uint32_t rom, vram, size; const struct hh_func_ent *funcs; unsigned count; };\n"
  + "".join("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n for n in provided))
w("sfrush_layout.h", "/* made by gen_syms.py */\n#define SFRUSH_ENTRY 0x%08Xu\n#define SFRUSH_SECTIONS %d\n" % (ENTRY, len(sections)))
print("gen_syms: %d functions, %d sections, %d replaced, %d stubs" % (count, len(sections),
      sum(n.startswith("hle_") for n in provided), sum(n.startswith("stub_") for n in provided)))
