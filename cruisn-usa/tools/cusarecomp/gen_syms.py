#!/usr/bin/env python3
"""gen_syms.py <rom.z64> <cusa_us_hle.txt> <outdir>

A Cruis'n USA (USA, Rev 2) ROM + our own analysis of it (analyze.py) -> what N64Recomp and the runtime need, in
<outdir>. Everything written is made from the player's ROM: it stays in the build tree, never in git or a zip.
  cusa.syms.toml     the functions by section; the libultra functions the runtime replaces are named hle_*, the rest of
                     libultra's kernel and drivers stub_<addr> (they stop with a message if the game ever calls one)
  cusa.recomp.toml   N64Recomp's configuration, with the waits' hooks
  cusa_functable.c   the functions by section (three overlays share an address: hh_recomp.c picks the loaded one)
  cusa_hle.h, cusa_layout.h"""
import hashlib, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Program, discover, load_sections, ENTRY
from mips import decode

SHA1 = "54a875ee0b482036fa401a6bc2b242699f0259f7"
ROM, HLE, OUT = sys.argv[1:4]
rom = open(ROM, "rb").read()
if hashlib.sha1(rom).hexdigest() != SHA1:
    sys.exit("not Cruis'n USA (USA, Rev 2), .z64")
names = {}
for line in open(HLE):
    line = line.split("#")[0].split()
    if len(line) == 2:
        names[int(line[1], 16)] = line[0]
EXCEPTIONS = range(0x80124A10, 0x80125280)  # libultra's exception handler and thread dispatcher, hand-written
LIBULTRA = 0x8011F990  # osInitialize, the first of libultra's functions
# branches that wait in place for an interrupt or another thread: section, address, the instruction there (checked), its condition
WAITS = [("main", 0x80111258, 0x55E0FFFF, "ctx->r15 != 0"), ("main", 0x80111AD0, 0x5700FFFF, "ctx->r24 != 0"),
         ("main", 0x80111B00, 0x51E0FFFF, "ctx->r15 == 0"), ("main", 0x80111B18, 0x5720FFFF, "ctx->r25 != 0"),
         ("main", 0x801112D4, 0x5440FFDD, "ctx->r2 != 0"), ("main", 0x80103E0C, 0x1616FFF2, "ctx->r16 != ctx->r22"),
         ("ovl4", 0x8003F238, 0x1420FFFB, "ctx->r1 != 0")]

sections = load_sections(rom)
main, shared = sections[0], [s for s in sections[1:] if s.vram == sections[1].vram]
apart = [s for s in sections[1:] if s not in shared]
found = {s.name: {} for s in sections}
for o in shared:  # each overlay of the shared address with everything that can be loaded beside it
    p = Program([main] + apart + [o])
    fs = discover(p, [a for a in names])
    for s in p.sections:
        got = {a: f for a, f in fs.items() if s.vram <= a < s.end}
        if s is not o and found[s.name] and set(found[s.name]) != set(got):
            sys.exit("%s reads differently beside %s" % (s.name, o.name))
        found[s.name] = got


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
        end = max(end, found[s.name][a].end)  # one entry jumps into the next function's body
        n = names.get(a) if s is main else None
        if n is None:
            n = "func_%s%08X" % ("" if s is main or s in apart else s.name + "_", a)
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
w("cusa.syms.toml", "\n".join(toml))
w("cusa.recomp.toml", '''[input]
symbols_file_path = "cusa.syms.toml"
rom_file_path = "%s"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"cusa_hle.h\\""
functions_per_output_file = 40
%s
[patches]
ignored = [ %s ]

%s''' % (os.path.abspath(ROM).replace("\\", "/"), "trace_mode = true\n" if os.environ.get("CUSA_TRACE") == "1" else "",
         ", ".join('"%s"' % x for x in ignored), "\n".join(hooks)))
w("cusa_functable.c", '/* made by gen_syms.py (addresses only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "cusa_hle.h"\n#include "cusa_layout.h"\n'
  + "".join("void %s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n" % (n, a) for n, a in provided.items() if n.startswith("stub_"))
  + "\n".join(table) + "\nconst struct hh_section hh_sections[] = {\n" + "\n".join(tops) + "\n};\nconst unsigned hh_section_count = CUSA_SECTIONS;\n")
w("cusa_hle.h", "/* made by gen_syms.py: what the runtime provides */\n#pragma once\n#include <stdint.h>\n"
  "void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\nvoid hhSpinWait(void);\n"
  "struct hh_func_ent { uint32_t vram; recomp_func_t *fn; };\n"
  "struct hh_section { uint32_t rom, vram, size; const struct hh_func_ent *funcs; unsigned count; };\n"
  + "".join("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n for n in provided))
w("cusa_layout.h", "/* made by gen_syms.py */\n#define CUSA_ENTRY 0x%08Xu\n#define CUSA_SECTIONS %d\n" % (ENTRY, len(sections)))
print("gen_syms: %d functions, %d sections, %d replaced, %d stubs" % (count, len(sections),
      sum(n.startswith("hle_") for n in provided), sum(n.startswith("stub_") for n in provided)))
