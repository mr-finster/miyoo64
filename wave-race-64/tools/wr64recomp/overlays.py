"""overlays.py: the code outside the main segment of a Wave Race 64 (USA) ROM, found from the ROM itself.

codeseg   a second static segment (race code), DMAed once at boot by one routine and never replaced: analysed with main.
overlays  the game keeps a table in its data, one entry of eight words per overlay: ROM start and end, then the text,
          data and bss ranges; all share one address. The table is recognised by its shape (find_table)."""
import struct
from analyze import Section, Program, discover


def be32(b, o):
    return struct.unpack_from(">I", b, o)[0]


def find_table(rom, end=0x100000):
    """[(rom0, rom1, vram, text_end, bss_end)] : consecutive 8-word entries whose ranges chain up"""
    def entry(o):
        r0, r1, t0, t1, d0, d1, b0, b1 = struct.unpack_from(">8I", rom, o)
        ok = (0 < r0 < r1 <= len(rom) and t0 >> 24 == 0x80 and t0 < t1 == d0 <= d1 == b0 <= b1 and
              (r1 - r0) == (d1 - t0))
        return (r0, r1, t0, t1, b1) if ok else None
    for o in range(0x1000, end, 4):
        if entry(o) and entry(o + 32) and entry(o + 64):
            out = []
            while entry(o):
                out.append(entry(o))
                o += 32
            return out
    raise SystemExit("no overlay table found")


def after_return(q, a):
    """a call target shared by several overlays: here it is a start only right after a jr ra (and its padding)"""
    a -= 4
    while q.word(a - 4) == 0 and q.word(a) == 0:
        a -= 4
    # jr ra, its delay slot, then a; or one padding nop after a delay slot that is not a nop. Not a itself the delay slot
    # and not the instruction after a function's first one: the last round of a championship leaked the game thread's stack
    # through such a cut (overlay 16, 0x802C5B70 | 74: 96 bytes a frame until the display list's pointer was hit).
    return q.word(a - 4) == 0x03E00008 or (q.word(a) == 0 and q.word(a - 8) == 0x03E00008)


def overlay_program(prog, idx, ent):
    """the static code + one overlay; its text only (data and rodata follow), its entries the static code's calls
    into its range that start right after a function's end there"""
    r0, r1, v, tend, _ = ent
    sec = Section("ovl%d" % idx, v, prog.rom[r0:r1], rom=r0)
    sec.text_end = tend
    q = Program(prog.rom, prog.sections + [sec], prog.info, entries=set(prog.entries) | {v})
    ents = {v}
    for f in prog.funcs.values():
        for c in f.calls | f.tails:
            if v < c < tend and after_return(q, c):
                i = q.insn(c)
                if i is not None and i.op not in ("?", "nop"):
                    ents.add(c)
    q.entries |= ents
    q.overlay = sec
    funcs = discover(q, ents)
    of = {s: f for s, f in funcs.items() if v <= s < tend}
    own = set()
    for f in of.values():
        own |= f.calls | f.tails
    for s in sorted(of):
        if s in ents or s in own:
            continue
        if any(t != s and s in g.insns for t, g in of.items()):
            del of[s]
    return sec, of
