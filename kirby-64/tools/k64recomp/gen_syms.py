#!/usr/bin/env python3
"""gen_syms.py <rom> <outdir> <hle.txt> [stubs.txt]: our own analysis of a Kirby 64 (USA) ROM -> an N64Recomp symbols
TOML (the main segment and the 20 code overlays as sections, at their real ROM offsets), a config, the function tables
the runtime looks calls up in (main, then one table per overlay: hh/hh_ovl.c) and the layout the runtime needs
(k64_layout.h). Everything written is made from the player's ROM: it stays in the build tree.

hle.txt: "name vram" lines, the functions the runtime replaces (hle_*). stubs.txt: names of functions N64Recomp could
not translate (run_recomp.sh): each becomes a call into the runtime that stops with a message."""
import hashlib, os, pickle, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from analyze import Program, discover, plausible_start
from overlays import find_overlay_table, overlay_funcs, jal_targets, lui_pairs

rom = open(sys.argv[1], "rb").read()
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
names = {}
for line in open(sys.argv[3]):
    line = line.split("#")[0].split()
    if len(line) >= 2:
        names[int(line[1], 16)] = line[0]
stubs = set()
if len(sys.argv) > 4 and os.path.exists(sys.argv[4]):
    stubs = {l.strip() for l in open(sys.argv[4]) if l.strip()}


def analyse():
    p = Program(rom)
    main = p.sections[0]
    table = find_overlay_table(rom)
    texts = [(None, main.data[:main.text_end - main.vram])] + [(k, rom[e[0]:e[0] + e[3] - e[2]]) for k, e in enumerate(table)]
    datas = [(None, main.data[main.text_end - main.vram:])] + [(k, rom[e[0] + e[3] - e[2]:e[1]]) for k, e in enumerate(table)]
    calls = {k: jal_targets(t) for k, t in texts}
    ptrs = {k: lui_pairs(t) for k, t in texts}
    for k, d in datas:
        ptrs[k] |= set(struct.unpack(">%dI" % (len(d) // 4), d[:len(d) & ~3]))
    # level and object data outside the code pieces name functions too
    code_end = max(e[1] for e in table)
    wide = {w for w in struct.unpack(">%dI" % ((len(rom) - code_end) // 4), rom[code_end:]) if w >> 23 == 0x100}
    in_main = lambda a: main.vram <= a < main.text_end and not a & 3
    ex = set(names)
    for k in range(len(table)):
        ex |= {c for c in calls[k] if in_main(c) and plausible_start(p, c)}
        ex |= {c for c in ptrs[k] if in_main(c) and plausible_start(p, c) and p.word(c) >> 16 == 0x27BD}
    statf = {s: f for s, f in discover(p, ex).items() if not f.bad and in_main(s)}
    ovl, added = [], []
    for k, e in enumerate(table):
        # pieces at this address or over it are never loaded with this one
        other = [j for j in calls if j is None or (j != k and (table[j][4] <= e[2] or e[4] <= table[j][2]))]
        called, pointed = set(), {w for w in wide if e[2] <= w < e[3]}
        for j in other:
            called |= calls[j]
            pointed |= {a for a in ptrs[j] if e[2] <= a < e[3]}
        pointed |= {a for a in ptrs[k] if e[2] <= a < e[3]}
        of, more = overlay_funcs(rom, k, e, called, pointed)
        ovl.append((e, {s: f.end for s, f in of.items()}))
    return {"info": p.info, "main": (main.rom, main.vram, len(main.data), {s: f.end for s, f in statf.items()}), "ovl": ovl,
            "calls": calls}


src = b"".join(open(os.path.join(HERE, m), "rb").read() for m in ("analyze.py", "overlays.py", "mips.py", "gen_syms.py"))
key = hashlib.sha1(rom + repr(sorted(names.items())).encode() + src).hexdigest()
cache = os.path.join(out, "analysis.pkl")
A = None
if os.path.exists(cache):
    c = pickle.load(open(cache, "rb"))
    A = c if c.get("key") == key else None
if A is None:
    A = analyse()
    A["key"] = key
    pickle.dump(A, open(cache, "wb"))

mrom, mvram, msize, mainf = A["main"]
secs = [("main", mrom, mvram, msize, mainf, "func_")]
for k, (e, of) in enumerate(A["ovl"]):
    secs.append(("ovl%02d" % k, e[0], e[2], e[1] - e[0], of, "ovl%02d_" % k))


def rom_word(sec, a):
    return int.from_bytes(rom[sec[1] + a - sec[2]:][:4], "big")


def fname(sec, s):
    nm = names[s] if s in names and (sec[0] == "main" or s >= 0x80300000) else "%s%08X" % (sec[5], s)
    return "stub_" + nm if nm in stubs else nm


toml, allnames = [], []
for sec in secs:
    name, r, v, n, fs, pre = sec
    starts = sorted(fs)
    toml.append('[[section]]\nname = "%s"\nrom = 0x%X\nvram = 0x%X\nsize = 0x%X\n' % (name, r, v, n))
    toml.append("functions = [")
    for k, s in enumerate(starts):
        # to the next start, unless what lies between is not this function's code: then its own end
        end = starts[k + 1] if k + 1 < len(starts) else fs[s]
        if fs[s] < end and any(rom_word(sec, x) for x in range(fs[s], end, 4)):
            end = fs[s]
        end = max(end, s + 4)
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (fname(sec, s), s, end - s))
        allnames.append(fname(sec, s))
    toml.append("]\n")
open(os.path.join(out, "k64.syms.toml"), "w").write("\n".join(toml))
# osContInit is replaced, the EEPROM timer queue it makes is still used (hh_k64.c)
# the sound thread reads AI_LEN (0xA4500004) itself, in two places: the runtime refreshes the word first
HOOKS = "".join('\n[[patches.hook]]\nfunc = "%s"\nbefore_vram = 0x%08X\ntext = "{ extern void %s(uint8_t *, recomp_context *); %s(rdram, ctx); }"\n' % (
    (lambda sc: fname(sc, max(s for s in sc[4] if s <= a)))(secs[1] if a == 0x800A3820 else secs[0]), a, h, h)
    for a, h in ((0x800042AC, "k64_cont_init"), (0x80020140, "k64_ai_len"), (0x80020808, "k64_ai_len"),
                    (0x80001CBC, "k64_drawn"),
                    (0x800A3820, "k64_mode")))  # the game's main loop, about to go to the part named at 0x800BE4F0
ign = sorted(n for n in allnames if n.startswith("hle_") or n.startswith("stub_"))
cfg = """[input]
symbols_file_path = "k64.syms.toml"
rom_file_path = "rom.z64"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"k64_hle.h\\""
functions_per_output_file = 60
%s
[patches]
ignored = [ %s ]
%s""" % ("trace_mode = true\n" if os.environ.get("K64_TRACE") == "1" else "", ", ".join('"%s"' % n for n in ign), HOOKS)
open(os.path.join(out, "k64.recomp.toml"), "w").write(cfg)

with open(os.path.join(out, "k64_functable.c"), "w") as f:
    f.write('/* made by gen_syms.py: every function of the recompiled code by address, the main segment and each code\n'
            ' * overlay (ROM layout only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "hh_ovl.h"\n')
    for sec in secs:
        for s in sorted(sec[4]):
            if fname(sec, s).startswith("stub_"):
                f.write('void %s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n' % (fname(sec, s), s))
    for sec in secs:
        f.write("static const struct hh_func_ent t_%s[] = {\n" % sec[0])
        for s in sorted(sec[4]):
            f.write("    { 0x%08Xu, %s },\n" % (s, fname(sec, s)))
        f.write("};\n")
    f.write("const struct hh_func_ent *const hh_func_table = t_main;\nconst unsigned hh_func_count = %d;\n" % len(mainf))
    f.write("const struct hh_ovl_ent hh_ovl_table[] = {\n")
    for sec in secs[1:]:
        f.write("    { 0x%Xu, 0x%Xu, 0x%08Xu, t_%s, %d },\n" % (sec[1], sec[3], sec[2], sec[0], len(sec[4])))
    f.write("    { 0, 0, 0, 0, 0 }\n};\nconst unsigned hh_ovl_count = %d;\n" % (len(secs) - 1))
with open(os.path.join(out, "k64_hle.h"), "w") as f:
    f.write("/* made by gen_syms.py: the functions the runtime provides */\n#pragma once\n")
    for n in ign:
        f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n)
    f.write("void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\n")
info = A["info"]
with open(os.path.join(out, "k64_layout.h"), "w") as f:
    f.write("/* made by gen_syms.py from the player's ROM (layout only) */\n")
    f.write("#define K64_ENTRY 0x%Xu\n#define K64_MAIN_ROM 0x%Xu\n#define K64_MAIN_SIZE 0x%Xu\n" % (info["entry"], mrom, msize))
    f.write("#define K64_MAIN_BSS0 0x%Xu\n#define K64_MAIN_BSS1 0x%Xu\n" % tuple(info["main_bss"]))
with open(os.path.join(out, "overlays.txt"), "w") as f:
    for sec in secs[1:]:
        f.write("%s rom %06X-%06X vram %08X size %06X functions %d\n" % (sec[0], sec[1], sec[1] + sec[3], sec[2], sec[3], len(sec[4])))
missing = sorted(a for a in names if a not in mainf and a < 0x80300000)
assert not missing, "replaced functions not found: " + " ".join("%08X" % a for a in missing)
# calls with no function at the target in any piece that can be there: a start our analysis missed
have = {s for sec in secs for s in sec[4]}
lost = sorted({c for k, cs in A["calls"].items() for c in cs if c not in have and any(x[2] <= c < x[2] + x[3] for x in secs)})
print("gen_syms: main %d functions (%d replaced), %d overlays with %d functions; %d call targets without a function %s" % (
    len(mainf), len(names), len(secs) - 1, sum(len(s[4]) for s in secs[1:]), len(lost), " ".join("%08X" % c for c in lost[:12])))
