#!/usr/bin/env python3
"""gen_syms.py <rom> <outdir> [hle.txt]: our own analysis of a Dr. Mario 64 (USA) ROM -> an N64Recomp symbols TOML,
the code image it reads (the boot code and the inflated main segment at fixed offsets), a config, and the layout the
runtime needs (drm_layout.h). Everything written is made from the player's ROM: it stays in the build tree."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Program, discover

rom = open(sys.argv[1], "rb").read()
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
names = {}
if len(sys.argv) > 3 and os.path.exists(sys.argv[3]):
    for line in open(sys.argv[3]):
        line = line.split("#")[0].split()
        if len(line) >= 2:
            names[int(line[1], 16)] = line[0]
p = Program(rom)
extra = [a for a in names]
funcs = discover(p, extra)
MAIN_OFF = 0x400000
image = bytearray(rom) + bytearray(MAIN_OFF + len(p.sections[1].data) - len(rom))
image[MAIN_OFF:MAIN_OFF + len(p.sections[1].data)] = p.sections[1].data
open(os.path.join(out, "image.bin"), "wb").write(image)
toml = []
for sec, romoff in ((p.sections[0], 0x1000), (p.sections[1], MAIN_OFF)):
    starts = sorted(a for a in funcs if sec.vram <= a < sec.end)
    toml.append('[[section]]\nname = "%s"\nrom = 0x%X\nvram = 0x%X\nsize = 0x%X\n' % (sec.name, romoff, sec.vram, len(sec.data)))
    toml.append("functions = [")
    for k, s in enumerate(starts):
        end = starts[k + 1] if k + 1 < len(starts) else funcs[s].end
        end = max(min(end, max(funcs[s].end, end)), s + 4)
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (names.get(s, "func_%08X" % s), s, end - s))
    toml.append("]\n")
open(os.path.join(out, "drm.syms.toml"), "w").write("\n".join(toml))
cfg = """[input]
symbols_file_path = "drm.syms.toml"
rom_file_path = "image.bin"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"drm_hle.h\\""
functions_per_output_file = 40
%s
[patches]
ignored = [ %s ]
""" % ("trace_mode = true\n" if os.environ.get("DRM_TRACE") == "1" else "", ", ".join('"%s"' % n for a, n in sorted(names.items()) if n.startswith("hle_") or n.startswith("stub_")))
open(os.path.join(out, "drm.recomp.toml"), "w").write(cfg)
allf = []
for sec in p.sections:
    for a in sorted(x for x in funcs if sec.vram <= x < sec.end):
        allf.append((a, names.get(a, "func_%08X" % a)))
with open(os.path.join(out, "drm_functable.c"), "w") as f:
    f.write('/* made by gen_syms.py: every function of the recompiled code by address (ROM layout only) */\n')
    f.write('#include "recomp.h"\n#include "funcs.h"\n')
    for a, n in allf:
        if n.startswith("stub_"):
            f.write('void %s(uint8_t *rdram, recomp_context *ctx) { extern void hh_recomp_stub(uint32_t, recomp_context *); hh_recomp_stub(0x%08Xu, ctx); }\n' % (n, a))
    f.write("const struct hh_func_ent { uint32_t vram; recomp_func_t *fn; } hh_func_table[] = {\n")
    for a, n in allf:
        f.write("    { 0x%08Xu, %s },\n" % (a, n))
    f.write("};\nconst unsigned hh_func_count = %d;\n" % len(allf))
with open(os.path.join(out, "drm_hle.h"), "w") as f:
    f.write("/* made by gen_syms.py: the functions the runtime provides */\n#pragma once\n")
    for a, n in sorted(names.items()):
        if n.startswith("hle_") or n.startswith("stub_"):
            f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n)
info = p.info
with open(os.path.join(out, "drm_layout.h"), "w") as f:
    f.write("/* made by gen_syms.py from the player's ROM (layout only) */\n")
    f.write("#define DRM_BOOT_VRAM 0x%Xu\n#define DRM_BOOT_ROM 0x1000u\n#define DRM_BOOT_SIZE 0x%Xu\n" % (p.sections[0].vram, len(p.sections[0].data)))
    f.write("#define DRM_MAIN_VRAM 0x%Xu\n#define DRM_MAIN_ROM 0x%Xu\n#define DRM_MAIN_SIZE 0x%Xu\n" % (p.sections[1].vram, info["main_rom"], len(p.sections[1].data)))
    f.write("#define DRM_MAIN_BSS0 0x%Xu\n#define DRM_MAIN_BSS1 0x%Xu\n#define DRM_ENTRY 0x%Xu\n" % (info["main_bss"][0], info["main_bss"][1], info["entry"]))
print("gen_syms: %d functions (%d named), image %d bytes" % (len(funcs), sum(1 for a in funcs if a in names), len(image)))
