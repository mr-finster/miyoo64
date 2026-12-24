#!/usr/bin/env python3
"""gen_syms.py <rom> <outdir> <hle.txt> [stubs.txt]: our own analysis of a Wave Race 64 (USA) ROM -> an N64Recomp symbols
TOML (the main segment and each code overlay as a section, at their real ROM offsets), a config, the function tables
the runtime looks calls up in (main, then one table per overlay: hh/hh_ovl.c) and the layout the runtime needs
(wr64_layout.h). Everything written is made from the player's ROM: it stays in the build tree.

hle.txt: "name vram" lines, the libultra functions the runtime replaces (hle_*) and named addresses the tools use
(wr64_dma: the game's DMA routine, whose calls give the overlays). stubs.txt: names of functions N64Recomp could not
translate (run_recomp.sh): each becomes a call into the runtime that stops with a message."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Program, discover
from overlays import find_table, overlay_program

rom = open(sys.argv[1], "rb").read()
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
names, tags = {}, {}
for line in open(sys.argv[3]):
    line = line.split("#")[0].split()
    if len(line) >= 2:
        if line[0].startswith("hle_"):
            names[int(line[1], 16)] = line[0]
        else:
            tags[line[0]] = int(line[1], 16)
stubs = set()
if len(sys.argv) > 4 and os.path.exists(sys.argv[4]):
    stubs = {l.strip() for l in open(sys.argv[4]) if l.strip()}

p = Program(rom)
main = p.sections[0]
# codeseg: the second static segment (DMAed once at boot), its ROM range and text end as the loader's constants give them
cs0, cs1, csv, cst = tags["wr64_codeseg_rom0"], tags["wr64_codeseg_rom1"], tags["wr64_codeseg_vram"], tags["wr64_codeseg_text_end"]
from analyze import Section
code = Section("codeseg", csv, rom[cs0:cs1], rom=cs0)
code.text_end = cst
p.sections.append(code)
funcs = discover(p, list(names))
statf = {s: f for s, f in funcs.items() if not f.bad}
ovls = find_table(rom)

# sections: (name, rom, vram, size, {start: Func}, prefix)
secs = [("main", main.rom, main.vram, len(main.data), {s: f for s, f in statf.items() if main.vram <= s < main.end}, "func_"),
        ("codeseg", cs0, csv, cs1 - cs0, {s: f for s, f in statf.items() if csv <= s < cst}, "func_")]
NSTATIC = len(secs)
for k, ent in enumerate(ovls):
    sec, of = overlay_program(p, k, ent)
    secs.append(("ovl%d" % k, ent[0], ent[2], ent[1] - ent[0], {s: f for s, f in of.items() if not f.bad}, "ovl%d_" % k))


def rom_word(sec, a):
    o = sec[1] + a - sec[2]
    return int.from_bytes(rom[o:o + 4], "big")


def fname(sec, s):
    if s in names:
        return names[s]
    return "%s%08X" % (sec[5], s)


toml, allnames = [], []
for sec in secs:
    name, r, v, n, fs, pre = sec
    starts = sorted(fs)
    toml.append('[[section]]\nname = "%s"\nrom = 0x%X\nvram = 0x%X\nsize = 0x%X\n' % (name, r, v, n))
    toml.append("functions = [")
    for k, s in enumerate(starts):
        # to the next start, unless what lies between is not this function's code (dead code we did not
        # analyse, data): then its own end
        end = starts[k + 1] if k + 1 < len(starts) else fs[s].end
        if fs[s].end < end and any(rom_word(sec, x) for x in range(fs[s].end, end, 4)):
            end = fs[s].end
        end = max(end, s + 4)
        nm = fname(sec, s)
        if nm in stubs:
            nm = "stub_" + nm
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (nm, s, end - s))
        allnames.append(nm)
    toml.append("]\n")
open(os.path.join(out, "wr64.syms.toml"), "w").write("\n".join(toml))
ign = sorted(n for n in allnames if n.startswith("hle_") or n.startswith("stub_"))
cfg = """[input]
symbols_file_path = "wr64.syms.toml"
rom_file_path = "rom.z64"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"wr64_hle.h\\""
functions_per_output_file = 40
%s
[patches]
ignored = [ %s ]
""" % ("trace_mode = true\n" if os.environ.get("WR64_TRACE") == "1" else "", ", ".join('"%s"' % n for n in ign))
open(os.path.join(out, "wr64.recomp.toml"), "w").write(cfg)

with open(os.path.join(out, "wr64_functable.c"), "w") as f:
    f.write('/* made by gen_syms.py: every function of the recompiled code by address, the main segment and each code\n'
            ' * overlay (ROM layout only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "hh_ovl.h"\n')
    for sec in secs:
        for s in sorted(sec[4]):
            nm = fname(sec, s)
            if nm in stubs:
                f.write('void stub_%s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n' % (nm, s))
    # the static table: main and codeseg together (sorted by address: main lies below)
    for nm0, group in [("main", secs[:NSTATIC])] + [(sec[0], [sec]) for sec in secs[NSTATIC:]]:
        f.write("static const struct hh_func_ent t_%s[] = {\n" % nm0)
        for sec, s in [(sec, s) for sec in group for s in sorted(sec[4])]:
            nm = fname(sec, s)
            f.write("    { 0x%08Xu, %s },\n" % (s, ("stub_" + nm) if nm in stubs else nm))
        f.write("};\n")
    f.write("const struct hh_func_ent *const hh_func_table = t_main;\nconst unsigned hh_func_count = %d;\n"
            % sum(len(x[4]) for x in secs[:NSTATIC]))
    f.write("const struct hh_ovl_ent hh_ovl_table[] = {\n")
    for sec in secs[NSTATIC:]:
        f.write("    { 0x%Xu, 0x%Xu, 0x%08Xu, t_%s, %d },\n" % (sec[1], sec[3], sec[2], sec[0], len(sec[4])))
    f.write("    { 0, 0, 0, 0, 0 }\n};\nconst unsigned hh_ovl_count = %d;\n" % (len(secs) - NSTATIC))
with open(os.path.join(out, "wr64_hle.h"), "w") as f:
    f.write("/* made by gen_syms.py: the functions the runtime provides */\n#pragma once\n")
    for n in ign:
        f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n)
    f.write("void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\n")
info = p.info
with open(os.path.join(out, "wr64_layout.h"), "w") as f:
    f.write("/* made by gen_syms.py from the player's ROM (layout only) */\n")
    f.write("#define WR64_ENTRY 0x%Xu\n#define WR64_MAIN_ROM 0x%Xu\n#define WR64_MAIN_SIZE 0x%Xu\n" % (info["entry"], main.rom, len(main.data)))
    f.write("#define WR64_MAIN_BSS0 0x%Xu\n#define WR64_MAIN_BSS1 0x%Xu\n" % info["main_bss"])
with open(os.path.join(out, "overlays.txt"), "w") as f:
    for sec in secs[NSTATIC:]:
        f.write("%s rom %06X-%06X vram %08X size %06X functions %d\n" % (sec[0], sec[1], sec[1] + sec[3], sec[2], sec[3], len(sec[4])))
print("gen_syms: main %d functions (%d replaced), %s" % (len(secs[0][4]), sum(1 for s in secs[0][4] if s in names),
      ", ".join("%s %d" % (s[0], len(s[4])) for s in secs[1:])))
