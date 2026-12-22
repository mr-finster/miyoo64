#!/usr/bin/env python3
"""ovl.py -- the game's overlays, put back as the N64 leaves them each time one is loaded.

On the N64, sys/dma.c's dmaLoadOverlay copies an overlay's code and data from the ROM and zeroes its .bss every time a
scene loads it, and dmaReadVPK0 inflates a compressed segment afresh: whatever the last visit left in that overlay's
variables is gone. The game counts on it (the window overlay's button-image list, UIButtonImage_*, is never emptied
when the name entry ends: Oak's lab finds it empty on the N64, because the window overlay was loaded again). Here the
game's code and data are linked into the executable once, so the port puts each overlay's data and .bss back itself
(hh/hh_snap.c, from dmaLoadOverlay and dmaReadVPK0 under SNAP_PORT).

This tool reads the matching N64 link's map (build/pokemonsnap.map) and the overlays the game loads (the OVERLAY()
tables of src/app_render/46270.c and src/sys/main.c, and the dmaReadVPK0 calls), and writes into OUT_DIR:
  ovl.mk        OVLSEG_<native object> := <segment>, for the C objects of those segments: their .data and .bss are
                renamed .hhovl_<segment>_data / _bss after compiling (hh/Makefile.handheld);
  ovl.ld        the linker script gathering each segment's sections (also relink.py's blobs of them) between
                hh_ovl_<segment>_{data,bss}_{start,end}, after .data and after .bss (inside the save states' range);
  ovl_table.c   the segments by their ROM start (what the game passes) with those bounds.

usage: ovl.py DECOMP BUILD_DIR OUT_DIR    (hh/Makefile.handheld; relink.py imports reset_segs)"""
import os, re, sys
sys.path.insert(0, os.path.dirname(__file__))
import n64map


def reset_segs(d):
    """the segments the game (re)loads: {name: (rom_start, vram)}"""
    names = []
    for f in ('src/app_render/46270.c', 'src/sys/main.c', 'src/app_level/504770.c'):
        t = open(os.path.join(d, f)).read()
        names += re.findall(r'OVERLAY\((\w+)\)', t)
        names += re.findall(r'dmaReadVPK0\(\(u32\*\)\s*(\w+)_ROM_START', t)
    syms = {}
    for line in open(os.path.join(d, 'build/pokemonsnap.map')):
        m = re.match(r'^\s+0x([0-9a-f]+)\s+(\w+)_(ROM_START|VRAM)\s+=', line)
        if m:
            syms.setdefault((m[2], m[3]), int(m[1], 16))
    out = {}
    for n in names:
        if (n, 'ROM_START') not in syms:
            sys.exit('ovl: no %s_ROM_START in the map' % n)
        out[n] = (syms[(n, 'ROM_START')], syms.get((n, 'VRAM'), 0))
    return out


def main():
    d, bd, od = sys.argv[1:4]
    segs = reset_segs(d)
    _secs, chunks = n64map.parse(os.path.join(d, 'build/pokemonsnap.map'))
    objseg = {}
    for c in chunks:
        if c.seg not in segs or not c.file.startswith('build/src/') or not c.file.endswith('.c.o'):
            continue
        if c.kind not in ('.data', '.bss'):
            continue
        o = os.path.join(bd, c.file[len('build/'):-len('.c.o')] + '.o')
        if objseg.setdefault(o, c.seg) != c.seg:
            sys.exit('ovl: %s is in two segments (%s, %s)' % (c.file, objseg[o], c.seg))
    with open(os.path.join(od, 'ovl.mk'), 'w') as f:
        for o in sorted(objseg):
            f.write('OVLSEG_%s := %s\n' % (o, objseg[o]))
    names = sorted(segs)
    with open(os.path.join(od, 'ovl.ld'), 'w') as f:
        f.write('/* made by hh/tools/ovl.py: each reloaded overlay\'s data and .bss together */\nSECTIONS {\n'
                '  .hhovl_data : ALIGN(16) {\n')
        for n in names:
            f.write('    hh_ovl_%s_data_start = .; KEEP(*(.hhovl_%s_data)) . = ALIGN(16); hh_ovl_%s_data_end = .;\n' % (n, n, n))
        f.write('  }\n} INSERT AFTER .data;\nSECTIONS {\n  .hhovl_bss (NOLOAD) : ALIGN(16) {\n')
        for n in names:
            f.write('    hh_ovl_%s_bss_start = .; *(.hhovl_%s_bss) . = ALIGN(16); hh_ovl_%s_bss_end = .;\n' % (n, n, n))
        f.write('  }\n} INSERT AFTER .bss;\n')
    with open(os.path.join(od, 'ovl_table.c'), 'w') as f:
        f.write('/* made by hh/tools/ovl.py: the overlays the game loads, by ROM start (hh_snap.c) */\n'
                '#include "hh_ovl.h"\n')
        for n in names:
            f.write('extern unsigned char hh_ovl_%s_data_start[], hh_ovl_%s_data_end[], hh_ovl_%s_bss_start[], '
                    'hh_ovl_%s_bss_end[];\n' % (n, n, n, n))
        f.write('const HhOvl hh_ovl_table[] = {\n')
        for n in names:
            rom, vram = segs[n]
            f.write('    { "%s", 0x%08X, 0x%08X, hh_ovl_%s_data_start, hh_ovl_%s_data_end, hh_ovl_%s_bss_start, '
                    'hh_ovl_%s_bss_end },\n' % (n, rom, vram, n, n, n, n))
        f.write('};\nconst int hh_ovl_count = %d;\n' % len(names))
    print('ovl: %d overlays, %d C objects' % (len(names), len(objseg)))


if __name__ == '__main__':
    main()
