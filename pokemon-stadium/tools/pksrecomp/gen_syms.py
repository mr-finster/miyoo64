#!/usr/bin/env python3
"""gen_syms.py <rom> <outdir> <hle.txt> [stubs.txt]: our own analysis of a Pokemon Stadium (USA) ROM -> an
N64Recomp symbols TOML (the main segment and the 77 code fragments as sections, at their real ROM offsets), a config,
the function tables the runtime looks calls up in (main, then one table per fragment: hh/hh_frag.c) and the layout the
runtime needs (pks_layout.h). Everything written is made from the player's ROM: it stays in the build tree.
gen_syms.py --patch <outdir>: after N64Recomp, makes the fragments' code relocatable (patch_code).

hle.txt: "name vram" lines, the functions the runtime replaces (hle_*), and "hook <C function> <function vram>
<before vram>": a call the recompiled function makes before that instruction. stubs.txt: names of functions N64Recomp
could not translate (run_recomp.sh): each becomes a call into the runtime that stops with a message."""
import glob, hashlib, os, pickle, re, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def patch_code(out):
    """An address in a fragment is made by a lui and the low halves that follow it. Adding how far the named fragment
    was moved to the lui's result moves them all, with no carry to look after: base + (hi << 16) - link + lo."""
    A = pickle.load(open(os.path.join(out, "analysis.pkl"), "rb"))
    luis, seen = A["luis"], set()
    pat = re.compile(r"^(\s*)// 0x([0-9A-F]{8}): lui ")
    asg = re.compile(r"^(\s*ctx->r\d+ = )(S32\(0X[0-9A-F]+ << 16\));\s*$")
    for p in sorted(glob.glob(os.path.join(out, "funcs", "*.c"))):
        L = open(p).read().split("\n")
        for k, l in enumerate(L):
            m = pat.match(l)
            a = int(m.group(2), 16) if m else None
            if a in luis:
                n = asg.match(L[k + 1])
                assert n, "%08X: not a lui's line: %s" % (a, L[k + 1])
                L[k + 1] = "%sADD32(%s, hh_frag_delta[0x%02X]);" % (n.group(1), n.group(2), luis[a])
                seen.add(a)
        open(p, "w").write("\n".join(L))
    left = sorted(set(luis) - seen)
    print("gen_syms: %d of %d fragment addresses made relocatable; not in any function: %d %s" % (
        len(seen), len(luis), len(left), " ".join("%08X" % a for a in left[:8])))


if sys.argv[1] == "--patch":
    patch_code(sys.argv[2])
    sys.exit(0)

from analyze import Program, discover, plausible_start, be32
from fragments import LO, HI, find_fragments, fragment_program

rom = open(sys.argv[1], "rb").read()
out = sys.argv[2]
os.makedirs(out, exist_ok=True)
names, hooks = {}, []
for line in open(sys.argv[3]):
    line = line.split("#")[0].split()
    if len(line) == 4 and line[0] == "hook":
        hooks.append((line[1], int(line[2], 16), int(line[3], 16)))
    elif len(line) == 2:
        names[int(line[1], 16)] = line[0]
stubs = set()
if len(sys.argv) > 4 and os.path.exists(sys.argv[4]):
    stubs = {l.strip() for l in open(sys.argv[4]) if l.strip()}


def analyse():
    p = Program(rom)
    main = p.sections[0]
    frags, named = find_fragments(rom)
    in_main = lambda a: main.vram <= a < main.text_end and not a & 3
    ex = set(names) | {h[1] for h in hooks}
    calls, maybe = set(), {a for a in named if a >= LO}
    for f in frags:
        for o, kind, a in f.refs:
            jal = kind == 4 and be32(f.data, o) >> 26 == 3
            if in_main(a):
                if jal or (kind in (2, 6) and plausible_start(p, a) and p.word(a) >> 16 == 0x27BD):
                    ex.add(a)
            elif a >= LO:
                if jal:
                    calls.add(a)
                elif a >> 20 != f.vram >> 20:
                    maybe.add(a)
        # calls to the main segment are not all in the table: they never need moving
        for o in range(0x20, f.text, 4):
            w = be32(f.data, o)
            t = 0x80000000 | (w & 0x3FFFFFF) << 2
            if w >> 26 == 3 and in_main(t) and plausible_start(p, t):   # some texts hold data too
                ex.add(t)
    mainf = {s: f for s, f in discover(p, ex).items() if in_main(s) and not f.bad}
    secs, luis, lost = [("main", main.rom, main.vram, len(main.data), {s: f.end for s, f in mainf.items()})], {}, []
    numbers = 0
    for f in frags:
        sec, fs, ents = fragment_program(rom, f, calls, maybe)
        lost += ["%s %08X %s" % (f.name, s, g.bad) for s, g in fs.items() if g.bad and s in ents]
        fs = {s: g.end for s, g in fs.items() if not g.bad}
        # the header's jump: the game calls a fragment at its first byte (jump and delay slot; N64Recomp's tail call)
        fs[f.vram] = f.vram + 8
        secs.append((f.name, f.rom, f.vram, len(f.data), fs))
        for o, kind, a in f.refs:
            if kind == 5 and LO <= a < HI:
                if a & 0xFFFFF == 0 and any(be32(f.data, o + 4 * k) == 0x3C010FF0 for k in range(1, 12)):
                    numbers += 1    # the fragment's number is taken from its address (before loading it): as linked
                    continue
                if a & 0xFFFFF == 0:
                    lost.append("%s+%X names %08X, a fragment's start" % (f.name, o, a))
                luis[f.vram + o] = (a >> 20 & 0xFF) - 0x10
    print("gen_syms: %d fragment numbers made from an address" % numbers)
    have = {s for sec in secs for s in sec[4]}
    allcalls = calls | {c for f in mainf.values() for c in f.calls}
    lost += ["call to %08X" % c for c in sorted(allcalls) if c not in have]
    return dict(info=p.info, secs=secs, luis=luis, lost=lost, ram={f.name: f.ram for f in frags})


src = b"".join(open(os.path.join(HERE, m), "rb").read() for m in ("analyze.py", "fragments.py", "mips.py", "gen_syms.py"))
key = hashlib.sha1(rom + repr((sorted(names.items()), hooks)).encode() + src).hexdigest()
cache = os.path.join(out, "analysis.pkl")
A = None
if os.path.exists(cache):
    c = pickle.load(open(cache, "rb"))
    A = c if c.get("key") == key else None
if A is None:
    A = analyse()
    A["key"] = key
    pickle.dump(A, open(cache, "wb"))
secs = A["secs"]
# the Game Boy emulator (GB Tower: needs a Transfer Pak), hand-written assembly that jumps between its pieces
stubs |= {"%s_%08X" % (s[0], a) for s in secs if s[0] == "frag_812" for a in s[4]}


def rom_word(sec, a):
    return int.from_bytes(rom[sec[1] + a - sec[2]:][:4], "big")


def fname(sec, s):
    nm = names[s] if s in names else "%s_%08X" % ("func" if sec[0] == "main" else sec[0], s)
    return "stub_" + nm if nm in stubs else nm


toml, allnames = [], []
for sec in secs:
    name, r, v, n, fs = sec
    starts = sorted(fs)
    toml.append('[[section]]\nname = "%s"\nrom = 0x%X\nvram = 0x%X\nsize = 0x%X\n' % (name, r, v, n))
    toml.append("functions = [")
    for k, s in enumerate(starts):
        # to the next start, unless what lies between is not this function's code: then its own end
        end = starts[k + 1] if k + 1 < len(starts) else fs[s]
        if s == v and k == 0 and name != "main":
            end = s + 8
        elif fs[s] < end and any(rom_word(sec, x) for x in range(fs[s], end, 4)):
            end = fs[s]
        end = max(end, s + 4)
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (fname(sec, s), s, end - s))
        allnames.append(fname(sec, s))
    toml.append("]\n")
open(os.path.join(out, "pks.syms.toml"), "w").write("\n".join(toml))


def hook_func(a):
    sec = next(s for s in secs if a in s[4])
    return fname(sec, a)


ign = sorted(n for n in allnames if n.startswith("hle_") or n.startswith("stub_"))
cfg = """[input]
symbols_file_path = "pks.syms.toml"
rom_file_path = "rom.z64"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"pks_hle.h\\""
functions_per_output_file = 60
%s
[patches]
ignored = [ %s ]
%s""" % ("trace_mode = true\n" if os.environ.get("PKS_TRACE") == "1" else "", ", ".join('"%s"' % n for n in ign),
         "".join('\n[[patches.hook]]\nfunc = "%s"\nbefore_vram = 0x%08X\ntext = "%s(rdram, ctx);"\n' % (
             hook_func(fv), bv, cn) for cn, fv, bv in hooks))
open(os.path.join(out, "pks.recomp.toml"), "w").write(cfg)

with open(os.path.join(out, "pks_functable.c"), "w") as f:
    f.write('/* made by gen_syms.py: every function of the recompiled code by address, the main segment and each code\n'
            ' * fragment (ROM layout only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "hh_ovl.h"\n')
    for sec in secs:
        for s in sorted(sec[4]):
            if fname(sec, s).startswith("stub_"):
                f.write('void %s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n' % (fname(sec, s), s))
    for sec in secs:
        f.write("static const struct hh_func_ent t_%s[] = {\n" % sec[0])
        for s in sorted(sec[4]):
            f.write("    { 0x%08Xu, %s },\n" % (s, fname(sec, s)))
        f.write("};\n")
    f.write("const struct hh_func_ent *const hh_func_table = t_main;\nconst unsigned hh_func_count = %d;\n" % len(secs[0][4]))
    f.write("const struct hh_ovl_ent hh_ovl_table[] = {\n")
    for sec in secs[1:]:
        f.write("    { 0x%Xu, 0x%Xu, 0x%08Xu, t_%s, %d },\n" % (sec[1], A["ram"][sec[0]], sec[2], sec[0], len(sec[4])))
    f.write("    { 0, 0, 0, 0, 0 }\n};\nconst unsigned hh_ovl_count = %d;\n" % (len(secs) - 1))
with open(os.path.join(out, "pks_hle.h"), "w") as f:
    f.write("/* made by gen_syms.py: the functions the runtime provides */\n#pragma once\n")
    for n in ign + sorted({h[0] for h in hooks}):
        f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n)
    f.write("void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\n")
    f.write("extern int32_t hh_frag_delta[]; /* by fragment: where it is loaded less where it was linked (hh_frag.c) */\n")
info = A["info"]
with open(os.path.join(out, "pks_layout.h"), "w") as f:
    f.write("/* made by gen_syms.py from the player's ROM (layout only) */\n")
    f.write("#define PKS_ENTRY 0x%Xu\n#define PKS_MAIN_ROM 0x%Xu\n#define PKS_MAIN_SIZE 0x%Xu\n" % (info["entry"], secs[0][1], secs[0][3]))
    f.write("#define PKS_MAIN_BSS0 0x%Xu\n#define PKS_MAIN_BSS1 0x%Xu\n" % tuple(info["main_bss"]))
with open(os.path.join(out, "fragments.txt"), "w") as f:
    for sec in secs[1:]:
        f.write("%s rom %06X-%06X vram %08X functions %d\n" % (sec[0], sec[1], sec[1] + sec[3], sec[2], len(sec[4])))
missing = sorted(a for a in names if a not in secs[0][4])
assert not missing, "replaced functions not found: " + " ".join("%08X" % a for a in missing)
print("gen_syms: main %d functions (%d replaced), %d fragments with %d functions; lost: %d %s" % (
    len(secs[0][4]), len(names), len(secs) - 1, sum(len(s[4]) for s in secs[1:]), len(A["lost"]), "; ".join(A["lost"][:20])))
