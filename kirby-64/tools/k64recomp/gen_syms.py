#!/usr/bin/env python3
"""gen_syms.py <rom.z64> <kirby.us.syms.toml> <hh_recomp.c> <outdir>

Kirby 64 (USA) + HALBERD's symbol file -> what N64Recomp and the runtime need, in <outdir> (kept out of git):
  k64.syms.toml     the symbols; libultra functions the runtime replaces are renamed hle_*, the rest of libultra's
                    os* / __os* stub_<addr> (they stop with a message if the game ever calls one)
  k64.recomp.toml   N64Recomp's configuration, with the game's patches and hooks
  k64_functable.c   the functions by section (the overlays share addresses: hh_recomp.c picks the loaded one)
  k64_hle.h, k64_layout.h
The symbol file is GPL-3.0-or-later (HALBERD); it is read from a checkout, not copied here."""
import hashlib, os, re, sys, tomllib

SHA1 = "6cea2d46b929a3bb347b060a77fccc83526fb855"
ROM, SYMS, RUNTIME, OUT = sys.argv[1:5]
rom = open(ROM, "rb").read()
if hashlib.sha1(rom).hexdigest() != SHA1:
    sys.exit("not Kirby 64 - The Crystal Shards (USA), .z64")
word = lambda off: int.from_bytes(rom[off:off + 4], "big")
sections = tomllib.load(open(SYMS, "rb"))["section"]
hle = set(re.findall(r"^void hle_(\w+)\(", open(RUNTIME).read(), re.M))

# Not recompilable or not wanted (HALBERD's kirby64.toml says why): self-decrypting code, RSP memory, a debug port
STUBS = ["tamper_check_ovl20", "check_sp_imem", "check_sp_dmem", "func_800A4414"]
RSP_TEXT = {"n_aspMainTextStart"}
# names N64Recomp keeps for itself and would not translate: libc / 64-bit helpers (translated under another name), and
# libultra's exception handler and pack checks (replaced with the rest of the kernel)
LIBC = {"__sinf", "__cosf", "memcpy", "strlen", "strchr", "__ull_rshift", "__ull_rem", "__ull_div", "__ll_lshift", "__ll_rem", "__ll_div", "__ll_mul",
        "__ull_divremi", "__ll_mod", "__ll_rshift"}
KERNEL = {"send_mesg", "handle_CpU", "corrupted_init", "corrupted"}
# address, the instruction there (checked), its replacement (None: kept), C to run before the address in the 4th column
PATCHES = [
    ("auThreadMain", 0x80020140, 0x8F190004, 0, 0x80020144, "ctx->r25 = hh_k64_ai_len();"),  # lw $t9, AI_LEN
    ("auThreadMain", 0x80020808, 0x8F2E0004, 0, 0x8002080C, "ctx->r14 = hh_k64_ai_len();"),  # lw $t6, AI_LEN
    ("func_800A74B0", 0x800A74B8, 0x0C0083AD, None, 0x800A74B8, "hhSpinWait();"),      # waits for the audio
    ("func_800A74D8", 0x800A7508, 0x0C0082EE, None, 0x800A7508, "hhSpinWait();"),      # waits for the music's end
    ("crash_screen_sleep", 0x800220F4, 0x0C00D184, None, 0x800220F4, "hhSpinWait();"),
    # the framebuffer swap that finds the drawing already done (always, here: on the N64 the RDP is still at it): the
    # scheduler's other branches first call the scene's post-process function, which draws the level's status panel
    ("scExecuteTask", 0x80001CBC, 0x0C0005DD, None, 0x80001CBC, "hh_k64_post_process(rdram, ctx);"),
]

os.makedirs(OUT, exist_ok=True)
seen, provided, ignored, missing = set(), {}, [], set(hle)
toml, table, tops = [], [], []
def rom_of(vram, name):
    for s in sections:
        if any(f["name"] == name for f in s["functions"]):
            return s["rom"] + vram - s["vram"]
    sys.exit("no function " + name)
patch_toml = []
for func, vram, old, new, before, text in PATCHES:
    if word(rom_of(vram, func)) != old:
        sys.exit("unexpected instruction at %08X" % vram)
    if new is not None:
        patch_toml.append('[[patches.instruction]]\nfunc = "%s"\nvram = 0x%08X\nvalue = 0x%08X\n' % (func, vram, new))
    patch_toml.append('[[patches.hook]]\nfunc = "%s"\nbefore_vram = 0x%08X\ntext = "%s"\n' % (func, before, text))
patch_toml.append('[[patches.hook]]\nfunc = "dma_overlay_load"\ntext = "hh_overlay_load((uint32_t)MEM_W(0, ctx->r4), '
                  '(uint32_t)MEM_W(4, ctx->r4), (uint32_t)MEM_W(8, ctx->r4));"\n')
patch_toml.append('[[patches.hook]]\nfunc = "fatal_printf"\ntext = "hh_k64_fatal_printf(ctx);"\n')
for i, s in enumerate(sections):
    toml.append('[[section]]\nname = "%s"\nrom = 0x%X\nvram = 0x%08X\nsize = 0x%X\nfunctions = [' % (s["name"], s["rom"], s["vram"], s["size"]))
    ents = []
    for f in sorted(s["functions"], key=lambda f: f["vram"]):
        n, a = f["name"], f["vram"]
        if n in hle:
            missing.discard(n); n = "hle_" + n
        elif re.match(r"(__)?os[A-Z]", n) or n in KERNEL:
            n = "stub_%08X" % a
        elif n in LIBC:
            n = "k64_" + n
        if n in seen:
            sys.exit("two functions named " + n)
        seen.add(n)
        if n.startswith(("hle_", "stub_")):
            provided[n] = a; ignored.append(n)
        elif n in RSP_TEXT:
            ignored.append(n)
        toml.append('    { name = "%s", vram = 0x%08X, size = 0x%X },' % (n, a, f["size"]))
        if n not in RSP_TEXT:
            ents.append("    { 0x%08Xu, %s }," % (a, n))
    toml.append("]\n")
    table.append("static const struct hh_func_ent sec%d[] = {\n%s\n};" % (i, "\n".join(ents)))
    tops.append("    { 0x%Xu, 0x%08Xu, 0x%Xu, sec%d, %d }, /* %s */" % (s["rom"], s["vram"], s["size"], i, len(ents), s["name"]))
w = lambda n, t: open(os.path.join(OUT, n), "w", newline="\n").write(t)
w("k64.syms.toml", "\n".join(toml))
q = lambda l: ", ".join('"%s"' % x for x in l)
w("k64.recomp.toml", '''[input]
symbols_file_path = "k64.syms.toml"
rom_file_path = "%s"
output_func_path = "funcs"
recomp_include = "#include \\"recomp.h\\"\\n#include \\"k64_hle.h\\""
functions_per_output_file = 40

[patches]
stubs = [ %s ]
ignored = [ %s ]

%s''' % (os.path.abspath(ROM).replace("\\", "/"), q(STUBS), q(ignored), "\n".join(patch_toml)))
w("k64_functable.c", '/* made by gen_syms.py (addresses only) */\n#include "recomp.h"\n#include "funcs.h"\n#include "k64_hle.h"\n#include "k64_layout.h"\n'
  + "".join("void %s(uint8_t *rdram, recomp_context *ctx) { hh_recomp_stub(0x%08Xu, ctx); }\n" % (n, a) for n, a in provided.items() if n.startswith("stub_"))
  + "\n".join(table) + "\nconst struct hh_section hh_sections[] = {\n" + "\n".join(tops) + "\n};\nconst unsigned hh_section_count = K64_SECTIONS;\n")
w("k64_hle.h", "/* made by gen_syms.py: what the runtime provides */\n#pragma once\n#include <stdint.h>\n"
  "void hh_recomp_stub(uint32_t vram, recomp_context *ctx);\nvoid hhSpinWait(void);\ngpr hh_k64_ai_len(void);\nvoid hh_k64_fatal_printf(recomp_context *ctx);\n"
  "void hh_k64_post_process(uint8_t *rdram, recomp_context *ctx);\n"
  "void hh_overlay_load(uint32_t rom, uint32_t rom_end, uint32_t vram);\n"
  "struct hh_func_ent { uint32_t vram; recomp_func_t *fn; };\n"
  "struct hh_section { uint32_t rom, vram, size; const struct hh_func_ent *funcs; unsigned count; };\n"
  + "".join("void %s(uint8_t *rdram, recomp_context *ctx);\n" % n for n in provided))
w("k64_layout.h", "/* made by gen_syms.py */\n#define K64_ENTRY 0x%08Xu\n#define K64_SECTIONS %d\n" % (word(8) - 0x100000, len(sections)))  # CIC 6103: the header's entry point is 1 MB too high
print("gen_syms: %d functions, %d sections, %d replaced, %d stubs" % (len(seen), len(sections),
      sum(n.startswith("hle_") for n in provided), sum(n.startswith("stub_") for n in provided)))
print("runtime functions this game has no symbol for:", " ".join(sorted(missing)) or "none")
