#!/usr/bin/env python3
"""gen_syms.py <rom> <outdir> <hle.txt> [stubs.txt]: our own analysis of a Yoshi's Story (USA) ROM -> an N64Recomp
symbols TOML (the main segment and the 304 overlays at the addresses they were linked for), a config, one function table
for the runtime's calls through pointers and the layout it needs (ys_layout.h). Everything written is made from the
player's ROM: it stays in the build tree.

hle.txt: "name vram" lines, the functions the runtime replaces (hle_*). stubs.txt: names of functions N64Recomp could
not translate (run_recomp.sh): each becomes a call into the runtime that stops with a message."""
import hashlib, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Program, discover, lui_constants, plausible_start
from overlays import find_overlays, overlay_program

rom = open(sys.argv[1], "rb").read()
pal = hashlib.sha1(rom).hexdigest() == "5b56ec1da78456f968129baddc1f233e1fb4f4f3"
if pal != (os.path.basename(sys.argv[3]) == "ys_pal_hle.txt"):
    sys.exit("PAL ROM and HLE list must match")
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
names = {}
for line in open(sys.argv[3]):
    line = line.split("#")[0].split()
    if len(line) >= 2:
        addr = int(line[1], 16)
        if addr in names or line[0] in names.values():
            sys.exit(f"Duplicate HLE entry: {line[0]} at {addr:08X}")
        names[addr] = line[0]
stubs = set()
if len(sys.argv) > 4 and os.path.exists(sys.argv[4]):
    stubs = {l.strip() for l in open(sys.argv[4]) if l.strip()}

ovls = [(ent,) + overlay_program(rom, ent) for ent in find_overlays(rom)]

p = Program(rom)
main = p.sections[0]
in_main = lambda a: main.vram <= a < main.text_end and not a & 3
extra, maybe = set(names), set()
for ent, sec, of in ovls:
    q = Program(rom, [sec], {"entry": sec.vram, "main_entry": sec.vram})
    for f in of.values():
        extra |= {c for c in f.calls | f.tails if in_main(c)}
        maybe |= {c for c in lui_constants(q, f) if in_main(c)}
    maybe |= {c for c in struct.unpack(">%dI" % (len(sec.data) // 4), sec.data) if in_main(c)}
# pointers to functions the pop-up book's data (outside main and the overlays) names
maybe |= {c for c in struct.unpack(">%dI" % (len(rom) // 4), rom) if in_main(c)}
extra |= {c for c in maybe if plausible_start(p, c) and p.word(c) >> 16 == 0x27BD}
statf = {s: f for s, f in discover(p, extra).items() if not f.bad and in_main(s)}

secs = [("main", main.rom, main.vram, len(main.data), statf)]
secs += [(sec.name, ent[0], ent[2], ent[1] - ent[0], of) for ent, sec, of in ovls]


def rom_word(sec, a):
    return struct.unpack_from(">I", rom, sec[1] + a - sec[2])[0]


def fname(s):
    nm = names.get(s, "func_%08X" % s)
    return "stub_" + nm if nm in stubs else nm


# The heap block an overlay came with (hh_ys.c hle_ys_ovl_load): the game's release (0x80064E84) and its "is this in the
# heap" (0x80064F94) get the block where the overlay's address is given
HOOKS = "".join('[[patches.hook]]\nfunc = "func_%s"\ntext = "ctx->r4 = (gpr)(int32_t)hh_ys_heap_ptr((uint32_t)ctx->r4);"\n' % a
                for a in (("800651A0", "800652B0") if pal else ("80064E84", "80064F94")))
toml, allnames = [], []
for sec in secs:
    name, r, v, n, fs = sec
    starts = sorted(fs)
    toml.append('[[section]]\nname = "%s"\nrom = 0x%X\nvram = 0x%X\nsize = 0x%X\n' % (name, r, v, n))
    toml.append("functions = [")
    for k, s in enumerate(starts):
        # to the next start, unless what lies between is not this function's code: then its own end
        end = starts[k + 1] if k + 1 < len(starts) else fs[s].end
        if fs[s].end < end and any(rom_word(sec, x) for x in range(fs[s].end, end, 4)):
            end = fs[s].end
        end = max(end, s + 4)
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (fname(s), s, end - s))
        allnames.append(fname(s))
    toml.append("]\n")
open(os.path.join(out, "ys.syms.toml"), "w").write("\n".join(toml))
ign = sorted(n for n in allnames if n.startswith("hle_") or n.startswith("stub_"))
cfg = """[input]
symbols_file_path = "ys.syms.toml"
rom_file_path = "rom.z64"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"ys_hle.h\\""
functions_per_output_file = 60
%s
[patches]
ignored = [ %s ]
%s""" % ("trace_mode = true\n" if os.environ.get("YS_TRACE") == "1" else "", ", ".join('"%s"' % n for n in ign), HOOKS)
open(os.path.join(out, "ys.recomp.toml"), "w").write(cfg)

flat = sorted((s, fname(s)) for sec in secs for s in sec[4])
with open(os.path.join(out, "ys_functable.c"), "w") as f:
    f.write('/* made by gen_syms.py: every function of the recompiled code by address (ROM layout only) */\n'
            '#include "recomp.h"\n#include "funcs.h"\n#include "hh_ovl.h"\n')
    for s, nm in flat:
        if nm.startswith("stub_"):
            f.write('void %s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n' % (nm, s))
    f.write("static const struct hh_func_ent t_all[] = {\n")
    for s, nm in flat:
        f.write("    { 0x%08Xu, %s },\n" % (s, nm))
    f.write("};\nconst struct hh_func_ent *const hh_func_table = t_all;\nconst unsigned hh_func_count = %d;\n" % len(flat))
    f.write("const struct hh_ovl_ent hh_ovl_table[] = { { 0, 0, 0, 0, 0 } };\nconst unsigned hh_ovl_count = 0;\n")
with open(os.path.join(out, "ys_hle.h"), "w") as f:
    f.write("/* made by gen_syms.py: the functions the runtime provides */\n#pragma once\n")
    for n in ign:
        f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n)
    f.write("void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\nuint32_t hh_ys_heap_ptr(uint32_t a);\n")
info = p.info
with open(os.path.join(out, "ys_layout.h"), "w") as f:
    f.write("/* made by gen_syms.py from the player's ROM (layout only) */\n")
    f.write("#if %sdefined(YS_PAL)\n#error Wrong region for generated symbols\n#endif\n" % ("!" if pal else ""))
    f.write("#define YS_ENTRY 0x%Xu\n#define YS_MAIN_ROM 0x%Xu\n#define YS_MAIN_SIZE 0x%Xu\n" % (info["entry"], main.rom, len(main.data)))
    f.write("#define YS_MAIN_BSS0 0x%Xu\n#define YS_MAIN_BSS1 0x%Xu\n" % info["main_bss"])
with open(os.path.join(out, "overlays.txt"), "w") as f:
    for ent, sec, of in ovls:
        f.write("rom %06X-%06X vram %08X-%08X text %X functions %d\n" % (*ent, sec.text_end - sec.vram, len(of)))
missing = sorted(a for a in names if a not in statf)
if missing:
    sys.exit("replaced functions not found: " + " ".join("%08X" % a for a in missing))
uncov = sorted(c for _, sec, of in ovls for f in of.values() for c in f.calls if sec.vram <= c < sec.end and c not in of)
print("gen_syms: main %d functions (%d replaced), %d overlays %d functions; %d overlay calls without a target" %
      (len(statf), len(names), len(ovls), sum(len(of) for _, _, of in ovls), len(uncov)))
if pal and (uncov or len(names) != 58 or len(stubs) != 7 or len(ign) != len(names) + len(stubs)):
    sys.exit("NYSP rev 0 requires 58 HLE replacements, seven stop stubs and resolved overlay calls")
