#!/usr/bin/env python3
"""recipes.py -- take the ROM's bytes out of the native binary and write how to put them back.

The game's C includes the assets splat extracted (display lists, vertices, textures, animation scripts) and
hh/tools/relink.py re-emits the data the decomp keeps as N64 bytes: the linked binary carries game data. This tool
finds every 4-byte word of the binary's data sections that is a word of the ROM in one of the byte orders the port
stores data in, zeroes it in a copy of the binary, and writes a recipe: spans of "the words at address A come from ROM
offset R, each in this byte order". hh/hh_recipes.c replays the recipe from the player's ROM before the game starts
and checks the result against a CRC-32 of the original bytes. The recipe holds numbers only (addresses, offsets,
byte orders, the CRC): no game data.

A word is only taken when the recipe gives back exactly the bytes the link made, so the replay is exact by
construction; whatever does not match (pointers, host-side tables, values the port computed) stays in the binary
and is what the release's leak scan measures.

    recipes.py snap.full rom.z64 snap snap.rcp --map snap.map

Byte orders (one per word, 4 bits): 0 as in the ROM; 1 the 32-bit word swapped; 2 both 16-bit halves swapped;
3 the first half swapped, then two bytes; 4 two bytes, then the second half swapped; 15 skip (the binary's own
bytes stay). The file (little-endian): 'SRCP', version 2, the build stamp of the binary it belongs to, the span
count, the word count, the CRC-32 of every recipe word's bytes in span order, the VPK0 stream count; per stream (its
ROM offset, where its inflated bytes sit in the source after the ROM, their size); then per span (address, source
offset, words) and the 4-bit orders of its words, two per byte, padded to 4 bytes."""
import re, struct, sys, zlib
import numpy as np
from elftools.elf.elffile import ELFFile

SKIP = 15
# native bytes from ROM bytes (r0 r1 r2 r3), per order; each is its own inverse
PERM = {0: (0, 1, 2, 3), 1: (3, 2, 1, 0), 2: (1, 0, 3, 2), 3: (1, 0, 2, 3), 4: (0, 1, 3, 2)}
PREF = (1, 2, 0, 3, 4)          # tie order: a word of 32-bit fields is the common case
MAX_SKIP_RUN = 16               # unmatched words a span may carry before it ends
MIN_SPAN = 3                    # a span with fewer non-zero words than this is left in the binary (chance matches)
EXCLUDE_SYMS = ('port_build_stamp', 'port_build_version', 'port_build_release')


def main():
    args = sys.argv[1:]
    mapf = None
    if '--map' in args:
        i = args.index('--map'); mapf = args[i + 1]; del args[i:i + 2]
    if mapf is None:
        sys.exit('recipes: --map <the link map> is needed (only the game\'s input sections are touched)')
    full, romf, outf, rcpf = args
    rom = open(romf, 'rb').read()
    if len(rom) % 4:
        rom += bytes(4 - len(rom) % 4)
    # the VPK0 streams, inflated (the decompilation's codec, tools/vpk0_codec.py; this runs in the build tree): the
    # data relinked from them (relink.py) comes from the copies hh_recipes.c inflates at start, placed after the ROM
    streams = []
    sys.path.insert(0, 'tools')
    from vpk0_codec import decompress_vpk0
    i = rom.find(b'vpk0')
    src = bytearray(rom)
    while i >= 0:
        if i % 16 == 0:
            try:
                d, _used = decompress_vpk0(rom[i:])
            except Exception:
                d = None
            if d and struct.unpack_from('>I', rom, i + 4)[0] == len(d):
                src += bytes(-len(src) % 16)
                streams.append((i, len(src), len(d)))
                src += d
        i = rom.find(b'vpk0', i + 4)
    src += bytes(-len(src) % 4)
    rom = bytes(src)
    # ROM words at 4-aligned offsets, as native integers: searchsorted on a byte-swapped array converts the whole
    # array on every call (16 MB per lookup)
    romw = np.frombuffer(rom, '>u4').astype(np.uint32)
    order = np.argsort(romw, kind='stable')
    sorted_w = romw[order]
    # ROM word pairs at 4-aligned offsets (word j and j + 1), sorted: the anchors
    pairs = (romw[:-1].astype(np.uint64) << np.uint64(32)) | romw[1:].astype(np.uint64)
    pair_order = np.argsort(pairs, kind='stable')
    pair_sorted = pairs[pair_order]
    del pairs
    rom_u8 = np.frombuffer(rom, np.uint8)

    elf_bytes = bytearray(open(full, 'rb').read())
    with open(full, 'rb') as f:
        e = ELFFile(f)
        loads = [(s['p_vaddr'], s['p_offset'], s['p_filesz']) for s in e.iter_segments() if s['p_type'] == 'PT_LOAD']
        secs = []
        for s in e.iter_sections():
            if s['sh_type'] != 'SHT_PROGBITS' or not (s['sh_flags'] & 2) or (s['sh_flags'] & 4):
                continue          # allocated, not code
            n = s.name
            if n.startswith(('.got', '.dynamic', '.init_array', '.fini_array', '.ARM', '.eh_frame', '.interp',
                             '.note', '.gnu', '.hash', '.dyn', '.rel', '.plt', '.jcr', '.tm_clone')):
                continue
            secs.append((n, s['sh_addr'], s['sh_size']))
        st = e.get_section_by_name('.symtab')
        if st is None:
            sys.exit('recipes: %s has no symbols (the unstripped link is needed)' % full)
        starts = {}
        excl = []
        stamp = None
        for sym in st.iter_symbols():
            if sym['st_shndx'] in ('SHN_UNDEF', 'SHN_ABS') or not sym.name or sym.name.startswith('$'):
                continue
            starts[sym['st_value']] = sym.name
            if sym.name in EXCLUDE_SYMS:
                excl.append((sym['st_value'], sym['st_value'] + max(sym['st_size'], 4)))
            if sym.name == 'port_build_stamp':
                stamp = sym['st_value']

    def foff(a):
        for v, o, n in loads:
            if v <= a < v + n:
                return o + a - v
        return None

    if stamp is None:
        sys.exit('recipes: no port_build_stamp in %s' % full)
    stamp_val = struct.unpack_from('<I', elf_bytes, foff(stamp))[0]

    # Only the game's own input sections are touched (the map: objects of the decomp's src/ and ultralib/, and the
    # relinker's data), never the port's (hh/), the C library's or libgcc's -- nor any mergeable section
    # (.rodata.str*, .rodata.cst*): the linker merges equal strings and constants across objects, so a literal the
    # port's code reads before the replay (a file name, a format) may sit in a game object's copy.
    allow = []
    pend = None
    for line in open(mapf):
        m = re.match(r'^ (\.\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)\s*$', line)
        if not m:
            m1 = re.match(r'^ (\.\S+)\s*$', line)
            if m1:
                pend = m1[1]
                continue
            m2 = re.match(r'^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)\s*$', line)
            if m2 and pend:
                m = (None, pend, m2[1], m2[2], m2[3])
            pend = None
            if not m:
                continue
        pend = None
        sec, a, n, obj = m[1], int(m[2], 16), int(m[3], 16), m[4]
        if not n or sec.startswith(('.rodata.str', '.rodata.cst', '.text', '.ARM', '.bss', '.debug')):
            continue
        game = re.search(r'/hh-[a-z]+/(src|ultralib)/', obj) or obj.endswith('/gen/data.o')
        if game and not re.search(r'/hh-[a-z]+/hh/', obj):
            allow.append((a, a + n))
    if not allow:
        sys.exit('recipes: no game input sections in %s' % mapf)

    spans = []          # (addr, rom, [orders])
    total_words = 0
    crc = 0
    matched_bytes = 0
    kept_nonzero = 0
    for name, base, size in secs:
        off = foff(base)
        if off is None:
            continue
        a0 = (base + 3) & ~3
        n = (base + size - a0) // 4
        if n <= 0:
            continue
        o0 = foff(a0)
        nat = np.frombuffer(bytes(elf_bytes[o0:o0 + 4 * n]), np.uint8).reshape(-1, 4)
        natw = nat.view('<u4').reshape(-1)
        rom_off = np.full(n, -1, np.int64)
        shape = np.full(n, SKIP, np.int8)
        dead = np.ones(n, bool)
        for lo, hi in allow:      # whole words inside a game input section only
            i0, i1 = max(0, (lo - a0 + 3) // 4), min(n, (hi - a0) // 4)
            if i0 < i1:
                dead[i0:i1] = False
        for lo, hi in excl:
            i0, i1 = max(0, (lo - a0) // 4), min(n, (hi - a0 + 3) // 4)
            if i0 < i1:
                dead[i0:i1] = True
        # the ROM word each native word would come from, per order
        inv = {k: nat[:, list(p)].copy().view('>u4').reshape(-1).astype(np.uint32) for k, p in PERM.items()}
        live = ~dead & (natw != 0)
        idx4 = 4 * np.arange(n, dtype=np.int64)

        def verify(base, ok):
            """per word: the first order (PREF) under which the ROM at base + 4*i gives the native bytes, else SKIP"""
            out = np.full(n, SKIP, np.int8)
            ro = base + idx4
            ok = ok & (ro >= 0) & (ro + 4 <= len(rom))
            w = np.nonzero(ok)[0]
            if len(w) == 0:
                return out, ro
            rb = rom_u8[ro[w, None] + np.arange(4)]
            nb = nat[w]
            for k in reversed(PREF):
                out[w[np.all(rb[:, list(PERM[k])] == nb, axis=1)]] = k
            return out, ro

        def take(base, ok, zeros=False):
            m, ro = verify(base, ok & (~dead if zeros else live) & (shape == SKIP))
            t = m != SKIP
            shape[t] = m[t]
            rom_off[t] = ro[t]
            return int(t.sum())

        NONE = np.iinfo(np.int64).min

        def fills(src, have):
            """the nearest base before and after each word, from the words that have one"""
            pos = np.where(have, np.arange(n), -1)
            fwd = np.maximum.accumulate(pos)
            pos2 = np.where(have, np.arange(n), n)
            bwd = np.minimum.accumulate(pos2[::-1])[::-1]
            f = np.where(fwd >= 0, src[np.clip(fwd, 0, n - 1)], 0)
            g = np.where(bwd < n, src[np.clip(bwd, 0, n - 1)], 0)
            return (f, fwd >= 0), (g, bwd < n)

        def grow(anchor):
            """take the anchored words, then the runs around them: a word between taken words most likely continues
            one of them (textures, vertex lists, display lists around a relocated pointer); repeat while it finds more"""
            has = anchor != NONE
            take(np.where(has, anchor, 0), has)
            for _round in range(8):
                got = (shape != SKIP) & (natw != 0)
                (f, fo), (g, go) = fills(np.where(got, rom_off - idx4, 0), got)
                k = take(f, fo) + take(g, go)
                (f, fo), (g, go) = fills(anchor, has)
                k += take(f, fo) + take(g, go)
                if k == 0:
                    break

        # anchors, strongest first: a word pair found in the ROM (under one order) gives its two words a base (ROM
        # offset - 4 * index; any copy will do: the replay checks every word), then a single word with at least three
        # different byte values; the rarer in the ROM, the earlier. The runs grow from each stage's anchors before the
        # next stage's (often chance matches) get a say.
        srt = np.sort(nat, axis=1)
        nd = (srt[:, 1:] != srt[:, :-1]).sum(1) + 1
        nd2 = np.zeros(n, np.int64)
        if n >= 2:
            both = np.concatenate([nat[:-1], nat[1:]], axis=1)
            both.sort(axis=1)
            nd2[:-1] = (both[:, 1:] != both[:, :-1]).sum(1) + 1
        for kind, most in (('pair', 1), ('pair', 8), ('pair', 64), ('word', 1), ('word', 64)):
            anchor = np.full(n, NONE, np.int64)
            free = live & (shape == SKIP)
            for k in PREF:
                if kind == 'pair':
                    if n < 2:
                        break
                    key = (inv[k][:-1].astype(np.uint64) << np.uint64(32)) | inv[k][1:].astype(np.uint64)
                    lo = np.searchsorted(pair_sorted, key, 'left'); hi = np.searchsorted(pair_sorted, key, 'right')
                    u = np.nonzero((hi - lo >= 1) & (hi - lo <= most) & free[:-1] & (nd2[:-1] >= 4) &
                                   (anchor[:-1] == NONE))[0]
                    b = 4 * pair_order[lo[u]].astype(np.int64) - idx4[u]
                    anchor[u] = b
                    anchor[u + 1] = np.where(anchor[u + 1] == NONE, b, anchor[u + 1])
                else:
                    lo = np.searchsorted(sorted_w, inv[k], 'left'); hi = np.searchsorted(sorted_w, inv[k], 'right')
                    u = np.nonzero((hi - lo >= 1) & (hi - lo <= most) & free & (nd >= 3) & (anchor == NONE))[0]
                    anchor[u] = 4 * order[lo[u]].astype(np.int64) - idx4[u]
            if (anchor != NONE).any():
                grow(anchor)
        # zero words inside runs: taken last, from the non-zero words around them (they keep spans whole)
        got = (shape != SKIP) & (natw != 0)
        (f, fo), (g, go) = fills(np.where(got, rom_off - idx4, 0), got)
        take(f, fo, True)
        take(g, go, True)
        def continues(j, ro):
            """the first order (PREF) under which the ROM at ro gives word j's native bytes, else SKIP"""
            if ro < 0 or ro + 4 > len(rom):
                return SKIP
            rb = rom_u8[ro:ro + 4]
            for k in PREF:
                if (rb[list(PERM[k])] == nat[j]).all():
                    return k
            return SKIP

        # spans: consecutive words whose ROM offsets step by 4, with up to MAX_SKIP_RUN skipped words inside
        i = 0
        while i < n:
            if shape[i] == SKIP:
                i += 1
                continue
            s0, r0 = i, int(rom_off[i])
            j, last = i + 1, i
            while j < n and j - last <= MAX_SKIP_RUN:
                if not dead[j] and (shape[j] == SKIP or int(rom_off[j]) != r0 + 4 * (j - s0)):
                    # repeating data (animation scripts: one command and a handful of floats over and over) verifies
                    # against several bases, and the runs grown from both sides interleave them: a word the ROM at
                    # this span's own base also gives continues the span
                    k = continues(j, r0 + 4 * (j - s0))
                    if k != SKIP:
                        shape[j] = k
                        rom_off[j] = r0 + 4 * (j - s0)
                    elif natw[j] == 0:
                        shape[j] = SKIP     # a zero word another base took: it stays in the binary, the span goes on
                if shape[j] != SKIP:
                    if int(rom_off[j]) != r0 + 4 * (j - s0):
                        break
                    last = j
                j += 1
            orders = [int(shape[k]) if shape[k] != SKIP and int(rom_off[k]) == r0 + 4 * (k - s0) else SKIP
                      for k in range(s0, last + 1)]
            if sum(1 for k in range(s0, last + 1) if orders[k - s0] != SKIP and natw[k]) >= MIN_SPAN:
                spans.append((a0 + 4 * s0, r0, orders))
            i = last + 1
        # zero the taken words in the output, and the CRC of their bytes
    out = bytearray(elf_bytes)
    for addr, r0, orders in spans:
        fo = foff(addr)
        for k, o in enumerate(orders):
            if o == SKIP:
                continue
            w = bytes(out[fo + 4 * k:fo + 4 * k + 4])
            rw = rom[r0 + 4 * k:r0 + 4 * k + 4]
            if bytes(rw[p] for p in PERM[o]) != w:
                sys.exit('recipes: internal error at %08x' % (addr + 4 * k))
            crc = zlib.crc32(w, crc)
            out[fo + 4 * k:fo + 4 * k + 4] = b'\0\0\0\0'
            total_words += 1
            if w != b'\0\0\0\0':
                matched_bytes += 4
    open(outf, 'wb').write(out)
    import os
    os.chmod(outf, 0o755)

    body = bytearray()
    for addr, r0, orders in spans:
        body += struct.pack('<III', addr, r0, len(orders))
        nib = bytearray((len(orders) + 1) // 2)
        for k, o in enumerate(orders):
            nib[k >> 1] |= (o & 15) << (4 * (k & 1))
        nib += bytes(-len(nib) % 4)
        body += nib
    hdr = struct.pack('<4sIIIIII', b'SRCP', 2, stamp_val, len(spans), total_words, crc & 0xffffffff, len(streams))
    for st in streams:
        hdr += struct.pack('<III', *st)
    open(rcpf, 'wb').write(hdr + body)
    # what stays: non-zero data words outside the port's objects that no recipe covers
    print('recipes: %d spans, %d words (%d KB of data) from the ROM and %d VPK0 streams; recipe %d KB; stamp %08x'
          % (len(spans), total_words, matched_bytes >> 10, len(streams), (len(hdr) + len(body)) >> 10, stamp_val),
          file=sys.stderr)


if __name__ == '__main__':
    main()
