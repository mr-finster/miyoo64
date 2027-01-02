"""Generate N64Recomp input and DMA lookup tables for one verified Snap PAL image."""
import hashlib
import re
import os
import struct
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here.parents[1] / 'mario-party-3/tools/mp3recomp'))
from analyze import Section, Program, discover
from overlays import overlay_funcs, jal_targets


def records(img):
    # OverlayManager, then the scene manager's table. Skip the seven asset-only segments.
    for i, pos in enumerate([0x415c0] + list(range(0x572a0, 0x576b5, 36))):
        r, end, va, start, te, data, de, bss, be = struct.unpack_from('>9I', img, pos)
        if not (va == start < te <= data <= de <= bss <= be <= 0x80800000
                and 0 < r < end <= len(img) and end-r >= de-va):
            raise ValueError(f'bad overlay at {pos:x}')
        if te-va > 16:
            yield i, r, end, va, te


def sections(img, names):
    # The CIC 6103 entry is 1 MiB above the actual load address.
    main = Section('main', 0x80000400, img[0x1000:0x45f70], rom=0x1000)
    info = dict(entry=main.vram, main_entry=0x80000870)
    table = list(records(img))
    calls = jal_targets(img, 0x1000, 0x3e1b0-0x1000)
    for k, r, end, va, te in table:
        calls |= jal_targets(img, r, te-va)
    p = Program(img, [main], info)
    p.text_hi = {'main': 0x8003d5b0}
    starts = {a for a in calls if main.vram <= a < p.text_hi['main']} | set(names)
    fs = discover(p, starts)
    mainf = {s:f.end for s,f in fs.items() if not f.bad and main.vram <= s < p.text_hi['main']}
    yield ('main', main.rom, main.vram, len(main.data), mainf, 'func_')
    for k,r,end,va,te in table:
        ext = {a for a in calls if not va <= a < te}
        of = overlay_funcs(img, info, k, r, va, te, end-r, set(), ext)
        yield (f'ovl{k:03}', r, va, end-r, {s:f.end for s,f in of.items()}, f'ovl{k:03}_')


img = Path(sys.argv[1]).read_bytes()
out = Path(sys.argv[2])
profiles = dict(re.findall(r'\{"(NPF[DFIS])", "[^"]+", "([0-9a-f]{40})"', (here/'profiles.h').read_text()))
region = 'NPF' + out.name
if (len(img) != 0x1000000 or img[59:64] != region.encode() + b'\0'
        or hashlib.sha1(img).hexdigest() != profiles.get(region)):
    sys.exit(f'Expected an original {region} rev 0 in z64 byte order')
names = {int(a,16):n for line in (here/'hle.txt').read_text().splitlines()
         if line.startswith('hle_') for n,a in [line.split()]}
stubs = set((here/'stubs.txt').read_text().split())
secs = list(sections(img, names))
if len(secs) != 25 or not stubs <= {f"func_{s:08X}" for s in secs[0][4]}:
    sys.exit("Unexpected overlay or stub layout")

def rom_word(sec, a):
    o = sec[1] + a - sec[2]
    return int.from_bytes(img[o:o + 4], "big")


def fname(sec, s):
    if sec[0] == "main" and s in names:
        return names[s]
    if sec[0] == "ovl010":
        relative = s - (sec[2]+0x3060)
        flash = {-0x8c8:'Init',-0x774:'ReadStatus',-0x6a8:'ReadId',-0x590:'ClearStatus',
                 -0x524:'AllErase',-0x408:'SectorErase',-0x2dc:'WriteBuffer',
                 -0x210:'WriteArray',-0x10c:'ReadArray'}
        if relative in flash:
            return 'hle_osFlash' + flash[relative]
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
        if name == "main" and fs[s] < end and any(rom_word(sec, x) for x in range(fs[s], end, 4)):
            end = fs[s]
        end = max(end, s + 4)
        nm = fname(sec, s)
        if nm in stubs:
            nm = "stub_" + nm
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (nm, s, end - s))
        allnames.append(nm)
    toml.append("]\n")
open(os.path.join(out, "snap.syms.toml"), "w").write("\n".join(toml))
ign = sorted(n for n in allnames if n.startswith("hle_") or n.startswith("stub_"))
cfg = """[input]
symbols_file_path = "snap.syms.toml"
rom_file_path = "image.z64"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"snap_hle.h\\""
functions_per_output_file = 40
%s
[patches]
ignored = [ %s ]
""" % ("trace_mode = true\n" if os.environ.get("SNAP_TRACE") == "1" else "", ", ".join('"%s"' % n for n in ign))
open(os.path.join(out, "snap.recomp.toml"), "w").write(cfg)

with open(os.path.join(out, "snap_functable.c"), "w") as f:
    f.write('/* made by gen.py: every function of the recompiled code by address, the main segment and each code\n'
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
            f.write("    { 0x%08Xu, %s },\n" % (s, ("stub_" + nm) if nm in stubs else nm))
        f.write("};\n")
    f.write("const struct hh_func_ent *const hh_func_table = t_main;\nconst unsigned hh_func_count = %d;\n"
            % len(secs[0][4]))
    f.write("const struct hh_ovl_ent hh_ovl_table[] = {\n")
    for sec in secs[1:]:
        f.write("    { 0x%Xu, 0x%Xu, 0x%08Xu, t_%s, %d },\n" % (sec[1], sec[3], sec[2], sec[0], len(sec[4])))
    f.write("    { 0, 0, 0, 0, 0 }\n};\nconst unsigned hh_ovl_count = %d;\n" % (len(secs) - 1))
with open(os.path.join(out, "snap_hle.h"), "w") as f:
    f.write("/* made by gen.py: the functions the runtime provides */\n#pragma once\n")
    for n in ign:
        f.write("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n)
    f.write("void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\n")
print(sum(len(s[4]) for s in secs), 'functions,', len(secs)-1, 'overlays')
