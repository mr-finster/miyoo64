#!/usr/bin/env python3
"""sc64_gen.py <recipe dir> <rom> <out dir> <N64Recomp> [hle list]

StarCraft 64 (USA) -> a handheld build tree, from StarCraft64-recomp's recipe (github.com/n0madic/StarCraft64-recomp,
recipe/ntsc-u: names, addresses and sizes only) and the player's own ROM:

  out/rom.z64            the ROM in z64 order (checked: SHA-1 below)
  out/sc64.syms.toml     the recipe's symbols, the runtime's functions renamed hle_<name> / stub_<name>
  out/sc64.recomp.toml   the recipe's config (its instruction patches and hooks), those names ignored
  out/funcs/             N64Recomp's C of the game's code
  out/sc64_hle.h         the runtime's functions, declared
  out/sc64_stubs.c       a body for each stub_: stops with the address if the game ever calls it
  out/sc64_sections.c    every section's functions by address, for the runtime's lookup and its overlays
  out/sc64_layout.h      the entry point and the sections

Everything written is made from the player's ROM: it stays in the build tree, never in git or a zip.
"""
import hashlib
import os
import re
import subprocess
import sys

SHA1 = "a36d91b5aac7bb95df0d7de5f9814f5270e25c2b"

recipe, rom_path, out, recomp = sys.argv[1:5]
here = os.path.dirname(os.path.abspath(__file__))
hle_path = sys.argv[5] if len(sys.argv) > 5 else os.path.join(here, "sc64_hle.txt")
os.makedirs(out, exist_ok=True)
out = os.path.abspath(out)

# ---- the ROM ----------------------------------------------------------------------------------------------------
d = open(rom_path, "rb").read()
if d[:2] == b"\x37\x80":
    d = b"".join(d[i:i + 2][::-1] for i in range(0, len(d), 2))
elif d[:2] == b"\x40\x12":
    d = b"".join(d[i:i + 4][::-1] for i in range(0, len(d), 4))
if hashlib.sha1(d).hexdigest() != SHA1:
    sys.exit("not StarCraft 64 (USA): SHA-1 %s" % hashlib.sha1(d).hexdigest())
open(os.path.join(out, "rom.z64"), "wb").write(d)

# ---- the runtime's functions ------------------------------------------------------------------------------------
kinds = {}
for line in open(hle_path):
    f = line.split("#")[0].split()
    if len(f) == 2 and f[0] in ("hle", "stub"):
        kinds[f[1]] = f[0]

syms = open(os.path.join(recipe, "sc64.syms.toml")).read()
present = set(re.findall(r'name = "([^"]+)", vram', syms))
missing = sorted(n for n in kinds if n not in present)
if missing:
    sys.exit("in sc64_hle.txt but not in the recipe: " + " ".join(missing))
unhandled = sorted(n for n in present if not n.startswith("sc64_") and n not in kinds)
if unhandled:
    sys.exit("libultra functions in the recipe that sc64_hle.txt does not cover: " + " ".join(unhandled))

renamed = {n: "%s_%s" % (k, n) for n, k in kinds.items()}
syms = re.sub(r'name = "([^"]+)", vram',
              lambda m: 'name = "%s", vram' % renamed.get(m.group(1), m.group(1)), syms)
open(os.path.join(out, "sc64.syms.toml"), "w").write(syms)

# ---- the config: the recipe's patches and hooks, the runtime's names ignored -------------------------------------
cfg = open(os.path.join(recipe, "sc64.toml")).read()
cfg = cfg.replace("@ROM@", os.path.join(out, "rom.z64")).replace("@OUTPUT@", os.path.join(out, "funcs"))
ignored = ", ".join('"%s"' % v for v in sorted(renamed.values()))
cfg, n = re.subn(r"^ignored = \[\]$", "ignored = [ %s ]" % ignored, cfg, flags=re.M)
if n != 1:
    sys.exit("the recipe's config has no empty `ignored = []` to fill")
open(os.path.join(out, "sc64.recomp.toml"), "w").write(cfg)

# ---- N64Recomp ----------------------------------------------------------------------------------------------------
fd = os.path.join(out, "funcs")
if os.path.isdir(fd):
    for f in os.listdir(fd):
        os.remove(os.path.join(fd, f))
os.makedirs(fd, exist_ok=True)
r = subprocess.run([recomp, "sc64.recomp.toml"], cwd=out, capture_output=True, text=True)
log = r.stdout + r.stderr
open(os.path.join(out, "recomp.log"), "w").write(log)
if r.returncode != 0 or "Error" in log:
    print("\n".join(l for l in log.splitlines() if not l.startswith("[Info]"))[-3000:])
    sys.exit("N64Recomp failed (recomp.log)")

# ---- the sections, from the symbols (names, addresses, sizes) ----------------------------------------------------
sections = []
for m in re.finditer(r'\[\[section\]\]\s*name = "(\w+)"\s*rom = (0x[0-9A-Fa-f]+)\s*vram = (0x[0-9A-Fa-f]+)\s*'
                     r'size = (0x[0-9A-Fa-f]+)\s*functions = \[(.*?)\n\]', syms, re.S):
    funcs = [(int(v, 16), nm) for nm, v in re.findall(r'name = "([^"]+)", vram = (0x[0-9A-Fa-f]+)', m.group(5))]
    sections.append(dict(name=m.group(1), rom=int(m.group(2), 16), vram=int(m.group(3), 16),
                         size=int(m.group(4), 16), funcs=sorted(funcs)))
if [s["name"] for s in sections] != ["resident", "menu", "game"]:
    sys.exit("unexpected sections: %s" % [s["name"] for s in sections])

entry = int(re.search(r"entrypoint = (0x[0-9A-Fa-f]+)", cfg).group(1), 16)
gen_h = open(os.path.join(fd, "funcs.h")).read()


def cname(vram, name):
    # N64Recomp names the entry point's function recomp_entrypoint
    if vram == entry and "recomp_entrypoint" in gen_h:
        return "recomp_entrypoint"
    return name


with open(os.path.join(out, "sc64_hle.h"), "w") as f:
    f.write("/* made by sc64_gen.py: the functions the runtime provides */\n#pragma once\n#include \"recomp.h\"\n")
    for v in sorted(renamed.values()):
        f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % v)

with open(os.path.join(out, "sc64_stubs.c"), "w") as f:
    f.write("/* made by sc64_gen.py: libultra internals the runtime does not provide */\n#include \"recomp.h\"\n")
    f.write("void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\n")
    for s in sections:
        for v, nm in s["funcs"]:
            if nm.startswith("stub_"):
                f.write("void %s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n" % (nm, v))

with open(os.path.join(out, "sc64_sections.c"), "w") as f:
    f.write("/* made by sc64_gen.py: every section's functions by address (layout only) */\n")
    f.write('#include "recomp.h"\n#include "funcs.h"\n#include "sc64_hle.h"\n#include "hh_sections.h"\n')
    for i, s in enumerate(sections):
        f.write("static const struct hh_func_ent sec%d_funcs[] = {\n" % i)
        for v, nm in s["funcs"]:
            f.write("    { 0x%08Xu, %s },\n" % (v, cname(v, nm)))
        f.write("};\n")
    f.write("const struct hh_section hh_sections[] = {\n")
    for i, s in enumerate(sections):
        f.write('    { "%s", 0x%08Xu, 0x%08Xu, 0x%08Xu, sec%d_funcs, %d },\n'
                % (s["name"], s["rom"], s["vram"], s["size"], i, len(s["funcs"])))
    f.write("};\nconst unsigned hh_section_count = %d;\n" % len(sections))

with open(os.path.join(out, "sc64_layout.h"), "w") as f:
    f.write("/* made by sc64_gen.py from the recipe (layout only) */\n#pragma once\n")
    f.write("#define SC64_ENTRY 0x%08Xu\n" % entry)
    for s in sections:
        u = s["name"].upper()
        f.write("#define SC64_%s_ROM 0x%08Xu\n#define SC64_%s_VRAM 0x%08Xu\n#define SC64_%s_SIZE 0x%08Xu\n"
                % (u, s["rom"], u, s["vram"], u, s["size"]))

n_funcs = sum(len(s["funcs"]) for s in sections)
print("sc64_gen: %d functions in %d sections, %d hle, %d stubs, %d C files"
      % (n_funcs, len(sections), sum(1 for k in kinds.values() if k == "hle"),
         sum(1 for k in kinds.values() if k == "stub"), len([x for x in os.listdir(fd) if x.endswith(".c")])))
