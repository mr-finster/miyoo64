"""n64map.py -- read the matching build's linker map (build/pokemonsnap.map): the output
sections (VRAM, ROM) and every input chunk in them, with the symbols the map lists."""
import re

class Chunk:
    # osec: the output section as this parser has always read it (a name too long for its column, printed alone on its
    # line, is missed, so its chunks keep the section before; relink.py's pointer contexts are tuned on that). seg:
    # the segment the chunk really belongs to (the output section, wrapped names too, without '.' and '_bss').
    __slots__ = ('osec', 'kind', 'file', 'vram', 'size', 'rom', 'syms', 'seg')

def parse(path):
    secs = {}      # name -> (vram, size, rom)
    chunks = []
    cur = None
    seg = None
    pend_kind = None
    last = None
    wrapped = None
    segsecs = {}   # wrapped section name -> (vram, size, rom)
    for line in open(path):
        m = re.match(r'^(\.\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)(?:\s+load address 0x([0-9a-f]+))?', line)
        if m:
            rom = int(m[4], 16) if m[4] else None
            cur = m[1]; secs[cur] = (int(m[2], 16), int(m[3], 16), rom); last = None
            seg = cur
            continue
        m = re.match(r'^(\.[A-Za-z_]\w*)\s*$', line)
        if m:
            seg = m[1]; last = None; wrapped = seg
            continue
        m = re.match(r'^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)(?:\s+load address 0x([0-9a-f]+))?\s*$', line)
        if m and wrapped:
            # a wrapped section's own address line: its chunks' ROM is from here, not from the section before
            segsecs[wrapped] = (int(m[1], 16), int(m[2], 16), int(m[3], 16) if m[3] else None)
            wrapped = None
            continue
        wrapped = None
        m = re.match(r'^ (\.\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)', line)
        if not m:
            m2 = re.match(r'^ (\.\S+)\s*$', line)
            if m2:
                pend_kind = m2[1]; continue
            m3 = re.match(r'^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+\.o)\s*$', line)
            if m3 and pend_kind:
                m = (None, pend_kind, m3[1], m3[2], m3[3])
                pend_kind = None
            else:
                ms = re.match(r'^\s+0x([0-9a-f]+)\s+([A-Za-z_]\w*)\s*$', line)
                if ms and last is not None:
                    last.syms.append((int(ms[1], 16), ms[2]))
                continue
        pend_kind = None
        if cur is None or not m[4].endswith('.o'):
            continue
        c = Chunk(); c.osec = cur; c.kind = m[1]; c.file = m[4]
        c.seg = re.sub(r'_bss$', '', (seg or cur).lstrip('.'))
        c.vram = int(m[2], 16); c.size = int(m[3], 16); c.syms = []
        v, s, r = segsecs[seg] if seg in segsecs else secs[cur]
        c.rom = (r + c.vram - v) if r is not None and not c.kind.startswith('.bss') else None
        if c.size:
            chunks.append(c); last = c
        else:
            last = None
    return secs, chunks
