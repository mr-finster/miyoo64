#!/usr/bin/env python3
"""gen_syms.py <image> <outdir> <hle.txt> [stubs.txt]: our own analysis of a Mario Party 3 (USA or Europe) ROM's code image
(romimage.py) -> an N64Recomp symbols TOML (the main segment and every code overlay as a section, at their real ROM
offsets), a config, the function tables the runtime looks calls up in (main, then one table per overlay: hh/hh_ovl.c)
and the layout the runtime needs (mp3_layout.h). Everything written is made from the player's ROM: it stays in the
build tree.

hle.txt: "name vram" lines, the functions the runtime replaces (hle_*: libultra's, and setjmp/longjmp, which the
runtime runs on coroutines). stubs.txt: names of functions N64Recomp could not translate (run_recomp.sh): each becomes
a call into the runtime that stops with a message. The analysis is kept in <outdir>/analysis.pkl between the runs
run_recomp.sh makes (it changes only with the image or the HLE list)."""
import hashlib, os, pickle, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Program, discover
from overlays import find_overlay_table, overlay_funcs, jal_targets

img = open(sys.argv[1], "rb").read()
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
names = {}
for line in open(sys.argv[3]):
    line = line.split("#")[0].split()
    if len(line) >= 2 and line[0].startswith("hle_"):
        names[int(line[1], 16)] = line[0]
stubs = set()
if len(sys.argv) > 4 and os.path.exists(sys.argv[4]):
    stubs = {l.strip() for l in open(sys.argv[4]) if l.strip()}

# The macros the generated code gets for the calls that must stay in the caller's own C frame (hh/hh_jmp.c):
# setjmp returns twice, so it is a macro around a returns-twice host call.
MACROS = {"hle_setjmp": "HH_MIPS_SETJMP"}


def analyse():
    p = Program(img)
    funcs = discover(p, list(names))
    main = p.sections[0]
    mainf = {s: (f.end, f.bad) for s, f in funcs.items() if main.vram <= s < main.end and not f.bad}
    table, table_at = find_overlay_table(img, main)
    # the lower load address's overlays first: the scene overlays call into them
    board_base, scene_base = sorted({t[3] for t in table})
    low = [t for t in table if t[3] == board_base]
    high = [t for t in table if t[3] == scene_base]
    calls_low = set()
    for k, r, r1, v, te in high:
        calls_low |= {c for c in jal_targets(img, r, te - v) if c < scene_base}
    ext = set(mainf)
    ovl = {}
    lowf = set()
    for k, r, r1, v, te in low:
        of = overlay_funcs(img, p.info, k, r, v, te, r1 - r, calls_low, ext)
        ovl[k] = (r, v, r1 - r, te, {s: (f.end, f.bad) for s, f in of.items()})
        lowf |= set(of)
    for k, r, r1, v, te in high:
        of = overlay_funcs(img, p.info, k, r, v, te, r1 - r, set(), ext | lowf)
        ovl[k] = (r, v, r1 - r, te, {s: (f.end, f.bad) for s, f in of.items()})
    return {"info": p.info, "main": (main.rom, main.vram, len(main.data), mainf), "ovl": ovl,
            "table_at": table_at}


src = b"".join(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), m), "rb").read()
              for m in ("analyze.py", "overlays.py", "mips.py", "gen_syms.py"))
key = hashlib.sha1(img + repr(sorted(names.items())).encode() + src).hexdigest()
cache = os.path.join(out, "analysis.pkl")
A = None
if os.path.exists(cache):
    c = pickle.load(open(cache, "rb"))
    if c.get("key") == key:
        A = c
if A is None:
    A = analyse()
    A["key"] = key
    pickle.dump(A, open(cache, "wb"))

# sections: (name, rom, vram, size, {start: end}, prefix)
mrom, mvram, msize, mainf = A["main"]
secs = [("main", mrom, mvram, msize, {s: e for s, (e, b) in mainf.items()}, "func_")]
for k in sorted(A["ovl"]):
    r, v, n, te, of = A["ovl"][k]
    secs.append(("ovl%03d" % k, r, v, n, {s: e for s, (e, b) in of.items()}, "ovl%03d_" % k))


def rom_word(sec, a):
    o = sec[1] + a - sec[2]
    return int.from_bytes(img[o:o + 4], "big")


def fname(sec, s):
    if sec[0] == "main" and s in names:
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
        end = starts[k + 1] if k + 1 < len(starts) else fs[s]
        if fs[s] < end and any(rom_word(sec, x) for x in range(fs[s], end, 4)):
            end = fs[s]
        end = max(end, s + 4)
        nm = fname(sec, s)
        if nm in stubs:
            nm = "stub_" + nm
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (nm, s, end - s))
        allnames.append(nm)
    toml.append("]\n")
open(os.path.join(out, "mp3.syms.toml"), "w").write("\n".join(toml))
ign = sorted(n for n in allnames if n.startswith("hle_") or n.startswith("stub_"))
cfg = """[input]
symbols_file_path = "mp3.syms.toml"
rom_file_path = "image.z64"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"mp3_hle.h\\""
functions_per_output_file = 40
%s
[patches]
ignored = [ %s ]
""" % ("trace_mode = true\n" if os.environ.get("MP3_TRACE") == "1" else "", ", ".join('"%s"' % n for n in ign))
open(os.path.join(out, "mp3.recomp.toml"), "w").write(cfg)

with open(os.path.join(out, "mp3_functable.c"), "w") as f:
    f.write('/* made by gen_syms.py: every function of the recompiled code by address, the main segment and each code\n'
            ' * overlay (ROM layout only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "hh_ovl.h"\n')
    for sec in secs:
        for s in sorted(sec[4]):
            nm = fname(sec, s)
            if nm in stubs:
                f.write('void stub_%s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n' % (nm, s))
    for sec in secs:
        if sec[0] == "main":
            f.write("/* the replaced functions' own code, reached through a pointer */\n")
        f.write("static const struct hh_func_ent t_%s[] = {\n" % sec[0])
        for s in sorted(sec[4]):
            nm = fname(sec, s)
            if nm in MACROS:
                nm = "hh_mips_setjmp_ptr"
            f.write("    { 0x%08Xu, %s },\n" % (s, ("stub_" + nm) if nm in stubs else nm))
        f.write("};\n")
    f.write("const struct hh_func_ent *const hh_func_table = t_main;\nconst unsigned hh_func_count = %d;\n"
            % len(secs[0][4]))
    f.write("const struct hh_ovl_ent hh_ovl_table[] = {\n")
    for sec in secs[1:]:
        f.write("    { 0x%Xu, 0x%Xu, 0x%08Xu, t_%s, %d },\n" % (sec[1], sec[3], sec[2], sec[0], len(sec[4])))
    f.write("    { 0, 0, 0, 0, 0 }\n};\nconst unsigned hh_ovl_count = %d;\n" % (len(secs) - 1))
with open(os.path.join(out, "mp3_hle.h"), "w") as f:
    f.write("/* made by gen_syms.py: the functions the runtime provides */\n#pragma once\n")
    for n in ign:
        if n in MACROS:
            f.write('#include "hh_jmp.h"\n#define %s(rdram, ctx) %s(rdram, ctx)\n' % (n, MACROS[n]))
        else:
            f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n)
    f.write("void hh_mips_setjmp_ptr(uint8_t *rdram, recomp_context *ctx);\n")
    f.write("void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\n")
info = A["info"]
with open(os.path.join(out, "mp3_layout.h"), "w") as f:
    f.write("/* made by gen_syms.py from the player's ROM (layout only) */\n")
    f.write("#define MP3_ENTRY 0x%Xu\n#define MP3_MAIN_ROM 0x%Xu\n#define MP3_MAIN_SIZE 0x%Xu\n" % (info["entry"], mrom, msize))
    f.write("#define MP3_MAIN_BSS0 0x%Xu\n#define MP3_MAIN_BSS1 0x%Xu\n" % tuple(info["main_bss"]))
    f.write("#define MP3_OVL_TABLE 0x%Xu\n" % (mvram + A["table_at"] - mrom))
with open(os.path.join(out, "overlays.txt"), "w") as f:
    for sec in secs[1:]:
        f.write("%s rom %06X-%06X vram %08X size %06X functions %d\n" % (sec[0], sec[1], sec[1] + sec[3], sec[2], sec[3], len(sec[4])))
print("gen_syms: main %d functions (%d replaced), %d overlays with %d functions" % (
    len(secs[0][4]), sum(1 for s in secs[0][4] if s in names), len(secs) - 1, sum(len(s[4]) for s in secs[1:])))
