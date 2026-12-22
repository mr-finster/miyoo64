#!/usr/bin/env python3
"""gen_syms.py <rom> <outdir> <hle.txt> [stubs.txt]: our own analysis of a Mega Man 64 (USA) ROM -> an N64Recomp
symbols TOML (the main segment and each code overlay as a section, at their real ROM offsets), a config, the function
tables the runtime looks calls up in (main, then one table per overlay: hh/hh_ovl.c) and the layout the runtime needs
(mm64_layout.h). Everything written is made from the player's ROM: it stays in the build tree.

hle.txt: "name vram" lines, the libultra functions the runtime replaces (hle_*) and named addresses the tools use
(mm64_ovl_load: nusys's overlay call, whose calls give the overlays). stubs.txt: names of functions N64Recomp could not
translate (run_recomp.sh): each becomes a call into the runtime that stops with a message.

The analysis (the slow part) is kept in <outdir>/analysis.json and reused while the ROM is the same."""
import hashlib, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import Program, discover
from overlays import find_segments, overlay_program

rom = open(sys.argv[1], "rb").read()
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
names, tags, hooks = {}, {}, []
for line in open(sys.argv[3]):
    line = line.split("#")[0].split()
    if len(line) == 4 and line[0] == "hook":
        hooks.append((line[1], int(line[2], 16), int(line[3], 16)))
    elif len(line) >= 2:
        if line[0].startswith("hle_"):
            names[int(line[1], 16)] = line[0]
        else:
            tags[line[0]] = int(line[1], 16)
stubs = set()
if len(sys.argv) > 4 and os.path.exists(sys.argv[4]):
    stubs = {l.strip() for l in open(sys.argv[4]) if l.strip()}

key = hashlib.sha1(rom).hexdigest() + ":" + hashlib.sha1(open(sys.argv[3], "rb").read()).hexdigest() + ":" + \
    hashlib.sha1(b"".join(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), f), "rb").read()
                          for f in ("analyze.py", "overlays.py", "mips.py"))).hexdigest()
cache = os.path.join(out, "analysis.json")
A = None
if os.path.exists(cache):
    A = json.load(open(cache))
    if A.get("key") != key:
        A = None
if A is None:
    p = Program(rom)
    funcs = discover(p, list(names))
    main = p.sections[0]
    mainf = {s: f for s, f in funcs.items() if main.vram <= s < main.code_end and not f.bad}
    segs = find_segments(rom, p, tags["mm64_ovl_load"])
    secs = [dict(name="main", rom=main.rom, vram=main.vram, size=len(main.data),
                 funcs={"%08X" % s: f.end for s, f in mainf.items()})]
    calls_in = set()
    for f in mainf.values():
        calls_in |= f.calls
    # the fixed segments and the first table first: their calls into the second table's range are its entry points
    order = sorted(range(len(segs)), key=lambda k: (segs[k][0] is not None, segs[k][0] or 0))
    done = {}
    for k in order:
        table, idx, seg = segs[k]
        nm = "fix%d" % k if table is None else "ovl_%X_%02d" % (table & 0xFFFF, idx)
        q, sec, of = overlay_program(rom, p, nm, seg, calls_in)
        for f in of.values():
            calls_in |= f.calls
        done[k] = dict(name=nm, rom=seg[0], vram=seg[2], size=seg[1] - seg[0], text_end=seg[4],
                       funcs={"%08X" % s: f.end for s, f in of.items()})
    secs += [done[k] for k in range(len(segs))]
    A = dict(key=key, entry=p.info["entry"], main_entry=p.info["main_entry"], bss=list(p.info["main_bss"]),
             code_end=main.code_end, secs=secs)
    json.dump(A, open(cache, "w"))

secs = []
for s in A["secs"]:
    fs = {int(k, 16): v for k, v in s["funcs"].items()}
    secs.append((s["name"], s["rom"], s["vram"], s["size"], fs, "func_" if s["name"] == "main" else s["name"] + "_"))


def rom_word(sec, a):
    o = sec[1] + a - sec[2]
    return int.from_bytes(rom[o:o + 4], "big")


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
open(os.path.join(out, "mm64.syms.toml"), "w").write("\n".join(toml))
ign = sorted(n for n in allnames if n.startswith("hle_") or n.startswith("stub_"))
cfg = """[input]
symbols_file_path = "mm64.syms.toml"
rom_file_path = "rom.z64"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"mm64_hle.h\\""
functions_per_output_file = 40
%s
[patches]
ignored = [ %s ]
%s""" % ("trace_mode = true\n" if os.environ.get("MM64_TRACE") == "1" else "", ", ".join('"%s"' % n for n in ign),
       "".join('\n[[patches.hook]]\nfunc = "%s"\nbefore_vram = 0x%08X\ntext = "%s(rdram, ctx);"\n' % (
           fname(secs[0], fv), bv, cn) for cn, fv, bv in hooks))
open(os.path.join(out, "mm64.recomp.toml"), "w").write(cfg)

with open(os.path.join(out, "mm64_functable.c"), "w") as f:
    f.write('/* made by gen_syms.py: every function of the recompiled code by address, the main segment and each code\n'
            ' * overlay (ROM layout only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "hh_ovl.h"\n')
    for sec in secs:
        for s in sorted(sec[4]):
            nm = fname(sec, s)
            if nm in stubs:
                f.write('void stub_%s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n' % (nm, s))
    for k, sec in enumerate(secs):
        f.write("static const struct hh_func_ent t_%s[] = {\n" % sec[0])
        for s in sorted(sec[4]):
            nm = fname(sec, s)
            f.write("    { 0x%08Xu, %s },\n" % (s, ("stub_" + nm) if nm in stubs else nm))
        f.write("};\n")
    f.write("const struct hh_func_ent *const hh_func_table = t_main;\nconst unsigned hh_func_count = %d;\n"
            % len(secs[0][4]))
    f.write("const struct hh_ovl_ent hh_ovl_table[] = {\n")
    for sec in secs[1:]:
        f.write("    { 0x%Xu, 0x%Xu, 0x%08Xu, t_%s, %d },\n" % (sec[1], sec[3], sec[2], sec[0], len(sec[4])))
    f.write("    { 0, 0, 0, 0, 0 }\n};\nconst unsigned hh_ovl_count = %d;\n" % (len(secs) - 1))
with open(os.path.join(out, "mm64_hle.h"), "w") as f:
    f.write("/* made by gen_syms.py: the functions the runtime provides */\n#pragma once\n")
    for n in ign:
        f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n)
    f.write("void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\n")
    for cn, fv, bv in hooks:
        f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % cn)
main = A["secs"][0]
with open(os.path.join(out, "mm64_layout.h"), "w") as f:
    f.write("/* made by gen_syms.py from the player's ROM (layout only) */\n")
    f.write("#define MM64_ENTRY 0x%Xu\n#define MM64_MAIN_ROM 0x%Xu\n#define MM64_MAIN_SIZE 0x%Xu\n"
            % (A["entry"], main["rom"], main["size"]))
    f.write("#define MM64_MAIN_BSS0 0x%Xu\n#define MM64_MAIN_BSS1 0x%Xu\n" % tuple(A["bss"]))
with open(os.path.join(out, "overlays.txt"), "w") as f:
    for s in A["secs"][1:]:
        f.write("%s rom %06X-%06X vram %08X size %06X text %08X functions %d\n" % (
            s["name"], s["rom"], s["rom"] + s["size"], s["vram"], s["size"], s["text_end"], len(s["funcs"])))
print("gen_syms: main %d functions (%d replaced), %d overlays with %d functions" % (
    len(secs[0][4]), sum(1 for s in secs[0][4] if s in names), len(secs) - 1, sum(len(s[4]) for s in secs[1:])))
