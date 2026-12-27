"""fragments.py: the 77 code fragments of a Pokemon Stadium (USA) ROM, found from the ROM itself.

A fragment is a piece of code and data the game loads into its heap and relocates there. Each was linked for an address
of its own, a megabyte apart from 0x81000000 up: bits 20-27 less 0x10 are its number. It starts with a header:
    0x00  j <the entry>; nop                      0x08  "FRAGMENT"
    0x10  the header's size (0x20)                0x14  the relocation table's offset
    0x18  the size in the ROM                     0x1C  the size in RAM (the bss lies over the table)
The table: the number of entries, then the entries: bits 24-30 the kind (2 a word, 4 a jal, 5 / 6 a lui and its low
half), 0-23 the offset. The game moves each reference to where the fragment it names is loaded at that moment; one to a
fragment that is not loaded, or to the main segment, stays as it was linked."""
import re
import struct
from analyze import Section, Program, discover, plausible_start


LO, HI = 0x81000000, 0x90000000  # where fragments are linked


class Fragment:
    def __init__(self, rom, off):
        W = lambda o: struct.unpack_from(">I", rom, off + o)[0]
        self.rom = off
        self.entry = 0x80000000 | (W(0) & 0x3FFFFFF) << 2
        self.vram = self.entry & 0xFFF00000
        self.id = (self.vram >> 20 & 0xFF) - 0x10
        self.reloc, self.size, self.ram = W(0x14), W(0x18), W(0x1C)
        self.data = rom[off:off + self.reloc]
        self.name = "frag_%03X" % (self.vram >> 20)
        self.refs = []      # (offset, kind, the address it names); for a lui, that of the low half that follows it
        pend = {}
        for k in range(W(self.reloc)):
            r = W(self.reloc + 4 + 4 * k)
            kind, o = r >> 24 & 0x7F, r & 0xFFFFFF
            x = W(o)
            if kind == 2:
                self.refs.append((o, 2, x))
            elif kind == 4:
                self.refs.append((o, 4, 0x80000000 | (x & 0x3FFFFFF) << 2))
            elif kind == 5:
                pend[x >> 16 & 31] = [o, x & 0xFFFF, False]
            elif kind == 6:
                p = pend[x >> 21 & 31]
                a = ((p[1] << 16) + ((x & 0xFFFF) ^ 0x8000) - 0x8000) & 0xFFFFFFFF
                if not p[2]:
                    self.refs.append((p[0], 5, a))
                    p[2] = True
                self.refs.append((o, 6, a))
            else:
                raise AssertionError("fragment %06X: relocation kind %d" % (off, kind))
        # the text ends with the function that holds the last relocated instruction or the last one called
        self.text = self.function_end(max([0x20] + [o for o, kind, _ in self.refs if kind != 2]))

    def function_end(self, a):
        W = lambda o: struct.unpack_from(">I", self.data, o)[0]
        while a + 8 <= self.reloc and W(a) != 0x03E00008:
            a += 4
        return min(a + 8, self.reloc)


def find_fragments(rom):
    """(the code fragments, the addresses in them that the model files name: their nodes' callbacks)"""
    out, named = [], set()
    for m in re.finditer(b"FRAGMENT", rom):
        o = m.start() - 8
        if o < 0 or o & 3:
            continue
        w = struct.unpack_from(">8I", rom, o)
        if w[0] >> 26 != 2 or w[1] or w[4] != 0x20 or not 0x20 < w[5] <= w[6] <= len(rom) - o:
            continue
        f = Fragment(rom, o)
        if f.id < 0xEF:     # 0xEF: a model's, data with a small getter that the runtime reads itself (hh_frag.c)
            out.append(f)
        else:
            named |= {a for _, _, a in f.refs if LO <= a < HI and a >> 20 != f.vram >> 20}
    assert len({f.vram for f in out}) == len(out), "fragments share addresses"
    return out, named


def fragment_program(rom, f, calls, maybe):
    """(section, {start: Func}). calls: addresses other code calls (jal); maybe: addresses it only names. (The
    fragment's own words can be jump tables: discover() tells those apart.)"""
    for a in calls:
        if f.vram + f.text <= a < f.vram + f.reloc and not a & 3:
            f.text = max(f.text, f.function_end(a - f.vram))
    sec = Section(f.name, f.vram, f.data, rom=f.rom)
    sec.text_end = f.vram + f.text
    q = Program(rom, [sec], {"entry": f.entry, "main_entry": f.entry}, entries={f.entry})
    inside = lambda a: f.vram + 0x20 <= a < f.vram + f.text and not a & 3
    ents = {f.entry}
    ents |= {a for o, k, a in f.refs if k == 4 and inside(a)} | {a for a in calls if inside(a)}
    own = {a for o, k, a in f.refs if k == 6}     # made by code
    ents |= {a for a in maybe | own if inside(a) and plausible_start(q, a)}
    if q.word(f.vram + 0x20) >> 16 == 0x27BD:   # right after the header: no function's end before it to go by
        ents.add(f.vram + 0x20)
    q.entries = ents
    funcs = discover(q, ents)
    return sec, funcs, ents
