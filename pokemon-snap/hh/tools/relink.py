#!/usr/bin/env python3
"""relink.py -- give the natively compiled game the data the decomp still holds as raw N64
bytes, in host byte order, and define every symbol the decomp's linker script fixed.

The decomp keeps part of its data as spimdisasm .s files (asm/data) and as .bin pieces of
code segments, all big-endian, with pointers as N64 addresses. This tool:

  1. reads the types the C code declares for those symbols (DWARF of the native objects,
     built with -g), e.g. `extern SceneSetup D_800E8188_A0F718;`;
  2. rewrites each blob as host assembly: a typed symbol's scalars are byte-swapped per field
     and its pointers become relocations to the native symbol at that N64 address (or stay
     N64 numbers when they point into the RAM window: heaps, VPK buffers); an untyped word of
     asm data stays a host word (it is almost always a word, a float or a pointer); untyped
     .bin bytes stay as the ROM has them (textures, palettes, raw tables);
  3. writes syms.ld: linker-made section symbols as N64 numbers, and each fixed address the
     C code names as the native address it now has.

usage: relink.py DECOMP BUILD_GEN OBJ_LIST   (hh/Makefile.handheld)
  writes BUILD_GEN/syms.ld, BUILD_GEN/data/*.s (one per blob) and BUILD_GEN/data.list."""
import codecs, os, re, struct, sys
from collections import defaultdict
sys.path.insert(0, os.path.dirname(__file__))
import n64map, ovl
from elftools.elf.elffile import ELFFile

D, GEN, OBJLIST = sys.argv[1:4]
OBJS = open(OBJLIST).read().split()
secs, chunks = n64map.parse(os.path.join(D, 'build/pokemonsnap.map'))
LINKER = re.compile(r'_(ROM_START|ROM_END|VRAM|VRAM_END|TEXT_START|TEXT_END|DATA_START|DATA_END|RODATA_START|RODATA_END|BSS_START|BSS_END)$')
RAM_LO, RAM_HI = 0x80000000, 0x80800000   # the N64 DRAM window (hh_boot.c)
# asm data that names the right address by a symbol of the wrong overlay there: the Beach's Magikarp (an apple or a
# Pester Ball thrown into the sea can bring one out) is pokemon_common/magikarp/model.c's, not the main menu's
WRONG_OVERLAY = {'D_8034FAD8_main_menu_vpk0 + 0x3E0': 'magikarp_model'}
RESET_SEGS = ovl.reset_segs(D)             # the overlays the game reloads: their blobs go to sections of their own (ovl.py)

# ---------------------------------------------------------------- matching ELF symbols
elfsym = {}      # name -> (value, size, type, secname)
with open(os.path.join(D, 'build/pokemonsnap.elf'), 'rb') as f:
    e = ELFFile(f)
    sh = [s.name for s in e.iter_sections()]
    for s in e.get_section_by_name('.symtab').iter_symbols():
        if not s.name or s['st_info']['bind'] == 'STB_LOCAL' and s['st_info']['type'] in ('STT_SECTION', 'STT_FILE'):
            continue
        shn = s['st_shndx']
        sec = 'ABS' if shn == 'SHN_ABS' else (sh[shn] if isinstance(shn, int) else str(shn))
        elfsym.setdefault(s.name, (s['st_value'], s['st_size'], s['st_info']['type'], sec))

# chunk lookup
chunk_by_file = defaultdict(list)
for c in chunks:
    chunk_by_file[c.file].append(c)
def chunks_at(v, rom=None):
    hits = [c for c in chunks if c.vram <= v < c.vram + c.size]
    if rom is not None:
        # a D_<vram>_<rom> name: the chunk holding both (the name's ROM part tells overlays apart)
        both = [c for c in hits if c.rom is not None and c.rom <= rom < c.rom + c.size and c.rom + (v - c.vram) == rom]
        if both:
            return both
    return hits

# ---------------------------------------------------------------- native objects: defs, undefs, DWARF types
native_def = set()
native_undef = set()
refs_osec = defaultdict(set)       # symbol -> osecs of the objects that use it
types = {}                         # symbol -> layout (list of (off, kind, size)), total size, elem-array?
obj_osec = {}
for c in chunks:
    obj_osec.setdefault(c.file, c.osec)

def strip_cv(die):
    while die is not None and die.tag in ('DW_TAG_typedef', 'DW_TAG_const_type', 'DW_TAG_volatile_type', 'DW_TAG_restrict_type'):
        if 'DW_AT_type' not in die.attributes:
            return None
        die = die.get_DIE_from_attribute('DW_AT_type')
    return die

# Display lists in the blobs: a Gfx is two words, swapped, and the commands that carry an address in w1 have it
# relocated when it is an N64 RAM address (a vertex list, a display list, a texture, a matrix in the same data); the
# lists and vertices they reach are typed from the command (gfx_pc reads w1 as a real pointer above 0x40000000).
GFX_EL = [(0, 'g', 8, None)]
VTX_EL = [(0, 's', 2, None), (2, 's', 2, None), (4, 's', 2, None), (6, 's', 2, None), (8, 's', 2, None),
          (10, 's', 2, None), (12, 'b', 1, None), (13, 'b', 1, None), (14, 'b', 1, None), (15, 'b', 1, None)]
MTX_EL = [(4 * i, 's', 4, None) for i in range(16)]
PAYC_EL = [(0, 's', 4, None), (4, 'p', 4, 'hint:gfx')]      # DObjPayloadTypeC: {dlistID, Gfx *dlist}
PAYJ_EL = PAYC_EL + [(8, 'p', 4, 'hint:gfx')]               # DObjPayloadTypeJ: {dlistID, Gfx *, Gfx *}
DLPTRS_EL = [(0, 'p', 4, 'hint:gfx')]                       # render type F: Gfx *[] (NULL between groups)
G_VTX, G_MTX, G_MOVEWORD, G_MOVEMEM, G_DL, G_RDPHALF_1, G_SETTIMG, G_SETZIMG, G_SETCIMG = \
    0x01, 0xDA, 0xDB, 0xDC, 0xDE, 0xE1, 0xFD, 0xFE, 0xFF
G_ADDR_OPS = (G_VTX, G_MTX, G_MOVEMEM, G_DL, G_RDPHALF_1, G_SETTIMG, G_SETZIMG, G_SETCIMG)
def gfx_addr(data, p):
    """w1 of the command at p when it is an address"""
    op = data[p]
    if op in G_ADDR_OPS or (op == G_MOVEWORD and data[p + 1] == 6):     # G_MW_SEGMENT: a segment's base
        return struct.unpack_from('>I', data, p + 4)[0]
    return None
WORDS_EL = [(0, 's', 4, None)]
# InterpData (sys/interpolation.h): {u8 type; s16 numPoints; f32; Vec3f *points; f32 duration; f32 *paramPoints;
# FittingParams *speedFunc}, reached only through an animation script's ANIM_CMD_13 (a void* in AnimCmd)
INTERP_EL = [(0, 'b', 1, None), (1, 'b', 1, None), (2, 's', 2, None), (4, 's', 4, None), (8, 'p', 4, 'hint:words'),
             (12, 's', 4, None), (16, 'p', 4, 'hint:words'), (20, 'p', 4, 'hint:words')]
ANIMCMD_EL = [(0, 'P', 4, None)]
ANIM_CMD_JUMP, ANIM_CMD_13, ANIM_CMD_SET_ANIMATION = 1, 13, 14

def animcmd_len(data, o, end):
    """the bytes of the animation script at o (sys/anim.c's model, material and camera parsers): a command word
    (cmd << 25 | mask << 15 | n) and the words it takes, to ANIM_CMD_END or a jump (the script goes on elsewhere).
    An AnimCmd array runs to here, not to the next label: what follows (textures, other data) is not words."""
    p = o
    while p + 4 <= end:
        w = struct.unpack_from('>I', data, p)[0]
        cmd, mask = w >> 25, (w >> 15) & 0x3FF
        n = bin(mask).count('1')
        p += 4
        if cmd == 0:
            return p - o
        if cmd in (ANIM_CMD_JUMP, ANIM_CMD_SET_ANIMATION):
            return min(p + 4, end) - o
        if cmd in (2, 12, 15, 16):
            pass
        elif cmd in (3, 4, 7, 8, 9, 10, 11, 17, 18, 19, 20, 21):
            p += 4 * n
        elif cmd in (5, 6):
            p += 8 * n
        elif cmd == ANIM_CMD_13:
            p += 4 * max(1, bin(mask & 0x88).count('1'))
        elif cmd == 22:
            p += 4 * bin(mask & 0x1F).count('1')
        elif cmd == 23:
            p += 8
        else:
            return p - 4 - o          # not a command: the script ended before it
    return end - o

def animcmd_hint(data, p):
    """what an animation script's void* at p points to, from the command word before it (sys/anim.c): ANIM_CMD_13
    takes one or two InterpData paths (bit 0x08 and 0x80 of its parameter mask), ANIM_CMD_JUMP and
    ANIM_CMD_SET_ANIMATION another script"""
    if p < 4:
        return None
    w = struct.unpack_from('>I', data, p - 4)[0]
    if w >> 25 in (ANIM_CMD_JUMP, ANIM_CMD_SET_ANIMATION):
        return 'hint:animcmd'
    if w >> 25 == ANIM_CMD_13 and (w >> 15) & 0x3FF in (0x08, 0x80, 0x88):
        return 'hint:interp'
    if p >= 8:
        w = struct.unpack_from('>I', data, p - 8)[0]
        if w >> 25 == ANIM_CMD_13 and (w >> 15) & 0x3FF == 0x88:
            return 'hint:interp'
    return None

# void* fields whose pointee the game decides by use: (struct, member) -> what to type it as
VOID_HINTS = {('UnkEC64Arg3', 'unk04'): 'hint:payload',
              # a world block's model: by its renderFunc (world/block.c), a DObj payload (types A, C, the sky box) or
              # a model tree (types B, D)
              ('WorldBlockGFX', 'gfxData'): 'hint:worldgfx'}
# pointers to texture or palette bytes, whatever the C type says (libultra's sprite: `int *LUT`, `void *buf`)
IMAGE_MEMBERS = {('sprite', 'LUT'), ('bitmap', 'buf')}
NAMED_LAYOUTS = {}   # struct name -> (layout, size), for hints that name a struct (UnkEC64Arg3)   # a model tree node: a display list, or render type D's
                                                          # payload list {dlistID, dlist} ending with dlistID 4
# pointer members that hold an N64 RAM address the game means as such, kept as the number (the port's DRAM window at
# 0x80000000 is real memory): a scene's object heap (BufferSetup, a scene setup's first member) starts where an
# overlay ends on the N64 (`beach_assets_VRAM_END`); relocated, it would land on whatever native data the overlay
# map puts at that address, and the heap would overwrite it
N64_ADDR_MEMBERS = {'heapBase'}

def layout(die, depth=0):
    """[(off, kind, size)] for one object of this type; kind: 's' swap, 'p' pointer, 'b' bytes, 'n' an N64
    address kept as the number (N64_ADDR_MEMBERS). None: unknown."""
    die = strip_cv(die)
    if die is None or depth > 40:
        return None, 0
    t = die.tag
    if t in ('DW_TAG_base_type', 'DW_TAG_enumeration_type'):
        n = die.attributes['DW_AT_byte_size'].value
        return ([(0, 'b' if n == 1 else 's', n, None)], n)
    if t in ('DW_TAG_pointer_type', 'DW_TAG_subroutine_type'):
        pt = die.get_DIE_from_attribute('DW_AT_type') if t == 'DW_TAG_pointer_type' and 'DW_AT_type' in die.attributes else None
        return ([(0, 'p', 4, pt)], 4)
    if t == 'DW_TAG_array_type':
        el, es = layout(die.get_DIE_from_attribute('DW_AT_type'), depth + 1)
        if el is None:
            return None, 0
        n = None
        for ch in die.iter_children():
            if ch.tag == 'DW_TAG_subrange_type':
                if 'DW_AT_count' in ch.attributes:
                    n = ch.attributes['DW_AT_count'].value
                elif 'DW_AT_upper_bound' in ch.attributes:
                    n = ch.attributes['DW_AT_upper_bound'].value + 1
                    if not isinstance(n, int):
                        n = None
                break
        if n is None:
            return ('array', el, es), 0          # open array: repeat to the next label
        out = []
        for i in range(n):
            out += [(i * es + o, k, s, q) for o, k, s, q in el]
        return out, n * es
    if t in ('DW_TAG_structure_type', 'DW_TAG_union_type'):
        if 'DW_AT_byte_size' not in die.attributes:
            return None, 0
        size = die.attributes['DW_AT_byte_size'].value
        sname = die.attributes['DW_AT_name'].value.decode() if 'DW_AT_name' in die.attributes else ''
        mnames = [ch.attributes['DW_AT_name'].value.decode() for ch in die.iter_children()
                  if ch.tag == 'DW_TAG_member' and 'DW_AT_name' in ch.attributes]
        if t == 'DW_TAG_union_type' and size == 8 and 'words' in mnames and 'dma' in mnames:
            return list(GFX_EL), 8                       # Gfx
        members = []
        for ch in die.iter_children():
            if ch.tag != 'DW_TAG_member':
                continue
            off = ch.attributes['DW_AT_data_member_location'].value if 'DW_AT_data_member_location' in ch.attributes else 0
            ml, ms = layout(ch.get_DIE_from_attribute('DW_AT_type'), depth + 1)
            mname = ch.attributes['DW_AT_name'].value.decode() if 'DW_AT_name' in ch.attributes else ''
            if ml == [(0, 'p', 4, None)] and mname in N64_ADDR_MEMBERS:
                ml = [(0, 'n', 4, None)]
            if ml is not None and not isinstance(ml, tuple) and len(ml) == 1 and ml[0][1] == 'p' \
                    and (sname, mname) in IMAGE_MEMBERS:
                ml = [(0, 'p', 4, 'hint:image')]
            if ml == [(0, 'p', 4, None)] and (sname, mname) in VOID_HINTS:
                ml = [(0, 'p', 4, VOID_HINTS[(sname, mname)])]
            if ml is None or isinstance(ml, tuple):
                continue
            if 'DW_AT_bit_size' in ch.attributes:
                # a bitfield: swap its storage unit (the bit order inside it is not converted)
                ml = [(0, 's' if ms > 1 else 'b', ms, None)]
            members.append((off, ml, ms))
        if t == 'DW_TAG_union_type':
            if not members:
                return None, 0
            # the member with the most pointer/scalar structure wins (first on a tie)
            best = max(members, key=lambda m: (m[2], sum(1 for x in m[1] if x[1] in 'pP')))
            # 'P': a pointer that may as well hold a number (AnimCmd {u32 w; f32 f; void *ptr}): relocated when it
            # is an address like any pointer, but not proof that an array has ended when it is not one
            return [(o, 'P' if k == 'p' else k, sz, q) for o, k, sz, q in best[1]], size
        out = []
        named = sname
        for off, ml, ms in members:
            out += [(off + o, k, s, q) for o, k, s, q in ml]
        if named in ('UnkEC64Arg3',):
            NAMED_LAYOUTS.setdefault(named, (out, size))
        return out, size
    return None, 0

for o in OBJS:
    if '/hh/' in o:         # a port object: only its definitions count
        with open(o, 'rb') as f:
            for sy in ELFFile(f).get_section_by_name('.symtab').iter_symbols():
                if sy.name and sy['st_shndx'] != 'SHN_UNDEF' and sy['st_info']['bind'] != 'STB_LOCAL':
                    native_def.add(sy.name)
        continue
    rel = 'build/' + o.split('/hh-', 1)[1].split('/', 1)[1][:-2] + '.c.o'   # build/hh-miyoo/src/x.o -> build/src/x.c.o (the map's)
    osec = obj_osec.get(rel)
    with open(o, 'rb') as f:
        e = ELFFile(f)
        st = e.get_section_by_name('.symtab')
        for s in st.iter_symbols():
            if not s.name or s['st_info']['bind'] == 'STB_LOCAL':
                continue
            if s['st_shndx'] == 'SHN_UNDEF':
                native_undef.add(s.name)
                if osec:
                    refs_osec[s.name].add(osec)
            else:
                native_def.add(s.name)
        if not e.has_dwarf_info():
            continue
        dw = e.get_dwarf_info()
        for cu in dw.iter_CUs():
            top = cu.get_top_DIE()
            for die in top.iter_children():
                if die.tag != 'DW_TAG_variable' or 'DW_AT_name' not in die.attributes:
                    continue
                if 'DW_AT_declaration' not in die.attributes:
                    continue
                name = die.attributes['DW_AT_name'].value.decode()
                if name in types or name not in elfsym or 'DW_AT_type' not in die.attributes:
                    continue
                try:
                    types[name] = layout(die.get_DIE_from_attribute('DW_AT_type'))
                except Exception as ex:
                    pass
native_undef -= native_def

# ---------------------------------------------------------------- blobs
class Blob:
    """one input chunk of the matching link whose bytes we re-emit: asm data or a .bin"""
    def __init__(self, c, kind):
        self.c = c; self.kind = kind
        self.labels = {}     # offset -> name
        self.relocs = {}     # offset -> symbol expression (from .word sym in asm data)
        self.data = None
        self.label = None    # anchor name at offset 0

blobs = {}   # (file, vram) -> Blob

def load_asm(b):
    """bytes and labels of a spimdisasm data file"""
    src = os.path.join(D, b.c.file[len('build/'):-2])
    data = bytearray()
    # the N64 build pipes these files through iconv UTF-8 -> EUC-JP (configure.py): a string's characters past ASCII
    # (spimdisasm's 'Pok\u03b5mon', or a float it took for text, '>L\u9eba' = 0x3E4CCCCD) are EUC-JP bytes in the ROM
    for line in open(src, encoding='utf-8'):
        m = re.match(r'\s*/\*\s*([0-9A-F]+)\s+([0-9A-F]+)(?:\s+([0-9A-F]{8})\s*\*/)?', line)
        s = re.sub(r'/\*.*?\*/', '', line).strip()
        if not s:
            continue
        if s.startswith('dlabel') or s.startswith('glabel'):
            b.labels[len(data)] = s.split()[1]; continue
        op, _, arg = s.partition(' ')
        arg = arg.strip()
        if op == '.word':
            for v in arg.split(','):
                v = v.strip()
                if re.fullmatch(r'-?0x[0-9A-Fa-f]+|-?\d+', v):
                    data += struct.pack('>I', int(v, 0) & 0xffffffff)
                else:
                    # the word the ROM has there (spimdisasm's comment), for 'n' members that keep it as a number
                    w = int(m[3], 16) if m and m[3] and len(arg.split(',')) == 1 else 0
                    v = WRONG_OVERLAY.get(v, v)
                    b.relocs[len(data)] = v; data += struct.pack('>I', w)
        elif op == '.byte':
            for v in arg.split(','):
                data.append(int(v.strip(), 0) & 0xff)
        elif op == '.short':
            for v in arg.split(','):
                data += struct.pack('>H', int(v.strip(), 0) & 0xffff)
        elif op == '.float':
            for v in arg.split(','):
                data += struct.pack('>f', float(v))
        elif op == '.space':
            data += bytes(int(arg.split(',')[0], 0))
        elif op in ('.asciz', '.ascii'):
            lit = arg.strip()[1:-1].encode('euc-jp')    # a C string literal, bytes as the N64 build has them
            data += codecs.escape_decode(lit)[0] + (b'\0' if op == '.asciz' else b'')
        elif op == '.align':
            n = 1 << int(arg, 0)
            while len(data) % n:
                data.append(0)
        elif op in ('.section', '.include', 'nonmatching', 'enddlabel'):
            pass
    b.data = data

def get_blob(c):
    key = (c.file, c.vram)
    if key in blobs:
        return blobs[key]
    if c.file.endswith('.bin.o'):
        b = Blob(c, 'bin')
        b.data = bytearray(open(os.path.join(D, c.file[len('build/'):-2]), 'rb').read()[:c.size])
        b.label = f'__bin_{c.rom:X}' if c.rom is not None else f'__bin_v{c.vram:X}'
    elif '/asm/data/' in c.file and c.kind.startswith('.bss') and c.file.endswith('_vpk0_bss.bss.s.o'):
        # a VPK0 segment (the main menu's and the intro's models, sprites, animations): the N64 inflates it at run
        # time to VPK_VRAM, where the decomp's sentinel segment names its symbols. Here it is a blob like a .bin, from
        # splat's inflated copy (assets/<segment>.bin), typed and relinked; recipes.py takes its bytes from the
        # stream inflated at start (hh_recipes.c), so none of it ships.
        seg = os.path.basename(c.file)[:-len('_bss.bss.s.o')]
        b = Blob(c, 'vpk')
        raw = open(os.path.join(D, 'assets', seg + '.bin'), 'rb').read()
        b.data = bytearray(raw[:c.size]) + bytearray(max(0, c.size - len(raw)))
        for a, n in c.syms:
            b.labels[a - c.vram] = n
        b.label = f'__vpk_{seg}'
    elif '/asm/data/' in c.file and c.kind.startswith('.bss'):
        b = Blob(c, 'bss')
        b.data = bytearray(c.size)
        for a, n in c.syms:
            b.labels[a - c.vram] = n
        b.label = f'__asmbss_{c.vram:X}_{len(blobs)}'
    elif '/asm/data/' in c.file and not c.kind.startswith('.bss'):
        b = Blob(c, 'asm')
        load_asm(b)
        b.label = f'__asm_{c.vram:X}_{len(blobs)}'
    else:
        return None
    blobs[key] = b
    return b

# every asm data chunk is emitted (the game references its labels by name)
for c in chunks:
    if '/asm/data/' in c.file:
        get_blob(c)
# the symbols asm data points at are needed too
blob_defs = set()
for b in list(blobs.values()):
    blob_defs.update(b.labels.values())
for b in list(blobs.values()):
    for expr in b.relocs.values():
        n = expr.split('+')[0].split('-')[0].strip()
        if n not in native_def and n not in blob_defs:
            native_undef.add(n)

_MK = ('magikarp_textures', 'magikarp_model')
_PK = ('pikachu1', 'pikachu_model')
_ZB = ('zubat1', 'zubat_model')
_BB = ('bulbasaur1', 'bulbasaur_model')
LEVEL_POKEMON = {'beach': _MK + _PK, 'tunnel': _MK + _PK + _ZB, 'cave': _BB + _MK + _PK + _ZB, 'river': _BB + _MK + _PK,
                 'volcano': _MK, 'valley': _MK}
# the raw pointers fixed per loaded segment (rawfix, below): where they sit and the segments they point into
RAWFIX_SITES = re.compile(r'^\.(app_render|[a-z]+_code)$')    # the photo tables; a level's code
RAWFIX_SEGS = re.compile(r'^((beach|tunnel|cave|river|volcano|valley|rainbow)_(assets|extra|code)|(zubat|pikachu|bulbasaur)1'
                         r'|[a-z]+_model(_hd)?|magikarp_textures)$')    # a level's data and the Pokemon it DMAs in

class Ctx(str):
    """a pointer's context: the output section of the data it sits in (the name the picks are tuned on), and that data's
    segment (a wrapped output section holds several: .pokemon_album holds pokemon_report's code and sprites too)"""
    def __new__(cls, c):
        o = str.__new__(cls, c.osec)
        o.seg = c.seg
        return o

def pick(cands, ctx):
    if len(cands) <= 1:
        return cands[0] if cands else None
    same = [c for c in cands if c.osec == ctx]
    if len(same) > 1 and getattr(ctx, 'seg', None):
        own = [c for c in same if c.seg == ctx.seg]
        if own:
            same = own
    if same:
        return same[0]
    # app_render's tables (the camera check's photo re-render) name whichever level's and Pokemon's data is loaded at
    # an address: where one candidate is such a segment, the word stays an N64 number fixed per load (rawfix), not
    # app_level's .bss at the same address (Pikachu's hd model, 0x803B1B80, went to msg.c's .bss)
    if ctx == '.app_render' and any(RAWFIX_SEGS.match(c.seg) for c in cands):
        return None
    base = ctx.lstrip('.').split('_')[0] if ctx else ''
    # the level's own segments, by segment name, not output section (a wrapped output section name can hold another
    # level's chunk: .river_extra holds volcano_assets' textures at the River Bulbasaur's animation addresses)
    fam = [c for c in cands if c.seg.split('_')[0] == base]
    if not (ctx or '').endswith('_extra'):
        # <level>_extra is loaded only for the camera check's photo re-render (func_8009A8F0), where the course has
        # its Pokemon segments (bulbasaur1 in the River): the level's own code and assets never mean it
        fam = [c for c in fam if not c.seg.endswith('_extra')]
    if fam:
        return fam[0]
    # a level's own Pokemon segments, which it DMAs in with its code and assets (app_render/46270.c, func_8009AE0C):
    # Zubat's animations and model in the Tunnel are zubat1 and zubat_model, where other levels' data has that address
    lvl = LEVEL_POKEMON.get(base)
    if lvl:
        own = [c for c in cands if c.seg in lvl]
        if len(own) == 1:
            return own[0]
    # a level (its code, assets, Pokemon) sees the world and app_level segments loaded with it
    LEVEL = ('beach', 'tunnel', 'cave', 'river', 'volcano', 'valley', 'rainbow', 'world', 'app', 'magikarp',
             'pikachu', 'zubat', 'bulbasaur')
    if base in LEVEL or any(ctx.lstrip('.').startswith(x) for x in LEVEL):
        lv = [c for c in cands if c.seg.split('_')[0] in ('world', 'app')]   # by segment (.world_bss holds magikarp_textures)
        if len(lv) == 1:
            return lv[0]
    return None

def native_name_at(c, v):
    """a native symbol expression for N64 address v inside chunk c, or None"""
    if c.file.endswith('.bin.o') or ('/asm/data/' in c.file and (not c.kind.startswith('.bss') or
                                                                 c.file.endswith('_vpk0_bss.bss.s.o'))):
        b = get_blob(c)
        if b is None:
            return None
        off = v - c.vram
        if b.kind == 'asm':
            # nearest label at or below
            labs = [o for o in b.labels if o <= off]
            if labs:
                o = max(labs)
                return b.labels[o] + (f' + 0x{off - o:X}' if off != o else '')
        return b.label + (f' + 0x{off:X}' if off else '')
    cand = [(a, n) for a, n in c.syms if a <= v and n in native_def]
    if not cand:
        return None
    a, n = max(cand)
    return n + (f' + 0x{v - a:X}' if v != a else '')

DEBUGV = {int(x, 16) for x in os.environ.get('RELINK_DEBUGV', '').split(',') if x}
def resolve_ptr(v, ctx):
    """native expression for an N64 pointer value found in data of section ctx"""
    if v == 0 or not (RAM_LO <= v < RAM_HI):
        return None
    c = pick(chunks_at(v), ctx)
    if DEBUGV and v in DEBUGV:
        print('relink: debug 0x%08X in %s: %s -> %s' % (v, ctx, ' '.join('%s/%s/%s' % (x.osec, x.seg, x.file.split('/')[-1]) for x in chunks_at(v)),
              c and (c.osec, c.seg)), file=sys.stderr)
    if c is None:
        return None
    return native_name_at(c, v)

# ---------------------------------------------------------------- syms.ld
out = ['/* generated by tools/relink.py */']
unres = []
for s in sorted(native_undef):
    if s not in elfsym:
        continue
    v, size, typ, sec = elfsym[s]
    if LINKER.search(s):
        out.append(f'{s} = 0x{v:08X};'); continue
    if sec != 'ABS':
        continue                     # code or data the port itself must provide
    if not (RAM_LO <= v < RAM_HI):
        out.append(f'{s} = 0x{v:08X};'); continue
    m = re.match(r'D_[0-9A-F]{8}_([0-9A-F]+)$', s)
    if m:
        hits = chunks_at(v, int(m[1], 16))
    else:
        hits = chunks_at(v)
    ro = refs_osec.get(s, set())
    c = None
    m = re.match(r'([a-z0-9]+)_tex_', s)
    if m and len(hits) > 1:
        # <pokemon>_tex_<vram>: that Pokemon's textures, whichever level's segment the code that names it sits in
        own = [h for h in hits if f'/{m[1]}/' in h.file]
        if len(own) >= 1:
            hits = own[:1]
    elif m and not hits:
        own = [h for h in chunks if f'/{m[1]}/' in h.file and h.vram <= v < h.vram + h.size]
        hits = own[:1]
    if len(hits) == 1:
        c = hits[0]
    elif hits:
        for ctx in sorted(ro):       # sorted: the same choice on every run
            c = pick(hits, ctx)
            if c:
                break
    if c is None:
        unres.append(s); out.append(f'{s} = 0x{v:08X}; /* N64 RAM window */'); continue
    b = get_blob(c)
    if b is not None:
        b.labels.setdefault(v - c.vram, s)
        if b.labels[v - c.vram] == s:
            continue                 # defined by the blob itself
        out.append(f'{s} = {b.labels[v - c.vram]};'); continue
    expr = native_name_at(c, v)
    out.append(f'{s} = {expr};' if expr else f'{s} = 0x{v:08X}; /* no anchor */')

unres_set = set(unres)

# ---------------------------------------------------------------- type propagation through pointers
lay_cache = {}
pprio = {}        # DIE offset -> how telling its layout is (pointee_layout)
label_prio = {}   # label -> the priority of the type propagation gave it
def pointee_layout(die):
    if die is None:
        return None
    k = die.offset
    if k not in lay_cache:
        try:
            d = strip_cv(die)
            if d is None or d.tag in ('DW_TAG_subroutine_type',):
                lay_cache[k] = None
            else:
                el, es = layout(d)
                lay_cache[k] = ('array', el, es) if el is not None and not isinstance(el, tuple) and es else None
                if lay_cache[k] is not None:
                    # how telling the type is, when two pointers of different types reach one address: a struct
                    # over a union (Gfx) over a 1/2/8-byte scalar over a word (u32*, s32*, a pointer)
                    pprio[k] = 3 if d.tag == 'DW_TAG_structure_type' else 2 if d.tag == 'DW_TAG_union_type' else \
                        1 if es != 4 else 0
        except Exception:
            lay_cache[k] = None
    return lay_cache[k]

def hinted(pt, tb, toff):
    """the layout (and its priority) for a pointer's target: from its DWARF type, or from a hint"""
    if not isinstance(pt, str):
        return pointee_layout(pt), pprio.get(pt.offset, 0)
    if pt == 'hint:gfx':
        return ('array', GFX_EL, 8), 2
    if pt == 'hint:vtx':
        return ('array', VTX_EL, 16), 3
    if pt == 'hint:mtx':
        return ('array', MTX_EL, 64), 1
    if pt == 'hint:image':
        # a texture or palette (G_SETTIMG): the N64's bytes, whatever else points there; its label also ends an
        # array of pointers or words before it
        return ('array', [(0, 'b', 1, None)], 1), 4
    if pt == 'hint:tree' and 'UnkEC64Arg3' in NAMED_LAYOUTS:
        lay, size = NAMED_LAYOUTS['UnkEC64Arg3']
        return ('array', lay, size), 3
    if pt == 'hint:words':
        return ('array', WORDS_EL, 4), 0
    if pt == 'hint:interp':
        return ('array', INTERP_EL, 0x18), 3
    if pt == 'hint:animcmd':
        return ('array', ANIMCMD_EL, 4), 1
    if pt == 'hint:payload':
        # a list of {dlistID 0-3, display lists...} ending with dlistID 4 (render types C/D: one list each; J: two),
        # else a display list
        d = tb.data
        for el, es in ((PAYC_EL, 8), (PAYJ_EL, 12)):
            for k in range(32):
                q = toff + es * k
                if q + es > len(d):
                    break
                w = struct.unpack_from('>%dI' % (es // 4), d, q)
                if w[0] == 4 and k > 0:
                    return ('array', el, es), 3
                if w[0] > 3 or not all(x == 0 or RAM_LO <= x < RAM_HI for x in w[1:]):
                    break
        # a list of display list pointers: no display list starts with a zero word or an address
        if toff + 16 <= len(d):
            w = struct.unpack_from('>4I', d, toff)
            if all(x == 0 or RAM_LO <= x < RAM_HI for x in w) and sum(1 for x in w if x) >= 2:
                return ('array', DLPTRS_EL, 4), 3
        # one {dlistID, display list} (a node's entry in a shared table, no terminator of its own)
        if toff + 8 <= len(d):
            i, w1 = struct.unpack_from('>II', d, toff)
            if i <= 3 and RAM_LO <= w1 < RAM_HI:
                return ('array', PAYC_EL, 8), 3
        return ('array', GFX_EL, 8), 2
    return None, 0

def expand(lay, o, end, size=0, data=None):
    """a label's layout over its bytes (o to the next label): an open array repeats to the end; so does a single
    struct the decomp declares where the game walks an array of them (`extern UnkEC64Arg3 D_...;` for a model tree
    that ends with a marker element), when the bytes to the next label hold whole elements (and at most 12 bytes of
    alignment padding). With the blob's bytes, a repeat stops at the first element whose pointers are not pointers
    (neither NULL nor an N64 RAM address: the array has ended and other data follows), and a display list after its
    G_ENDDL."""
    guessed = False
    if not isinstance(lay, tuple) and size and end - o >= 2 * size and (end - o) % size <= 12:
        lay = ('array', lay, size)
        guessed = True
    if isinstance(lay, tuple):
        _, el, es = lay
        out = []
        k = 0
        ptrs = [oo for oo, kk, ss, qq in el if kk == 'p']
        gfx = el == GFX_EL
        if el == ANIMCMD_EL and data is not None:
            end = o + max(4, animcmd_len(data, o, end))
        check = True    # any array: the blobs carry few labels, an array must not run on through what follows it
        while es and o + (k + 1) * es <= end:
            q = o + k * es
            if data is not None and k > 0:
                if check and any(not (x == 0 or RAM_LO <= x < RAM_HI or x >> 24 < 0x10)
                                 for x in (struct.unpack_from('>I', data, q + oo)[0] for oo in ptrs)):
                    break
                if gfx and data[q - 8] == 0xDF:
                    break
            out += [(k * es + oo, kk, ss, qq) for oo, kk, ss, qq in el]; k += 1
        return out
    return lay

def blob_at(v, ctx):
    if not (RAM_LO <= v < RAM_HI):
        return None, None
    c = pick(chunks_at(v), ctx)
    if c is None:
        return None, None
    b = get_blob(c)
    return b, (v - c.vram if b else None)

def reloc_target(expr, v, ctx):
    """the blob and offset a `.word sym [+ off]` in asm data names (the ROM word v there tells the address; the
    symbol tells which overlay's chunk at that address)"""
    m = re.fullmatch(r'\s*([A-Za-z_][A-Za-z0-9_]*)\s*(?:\+\s*(0x[0-9A-Fa-f]+|\d+))?\s*', expr)
    if not m or not (RAM_LO <= v < RAM_HI):
        return None, None
    own = [c for c in chunks_at(v) if any(n == m[1] for a, n in c.syms)]
    if len(own) != 1:
        return blob_at(v, ctx)
    b = get_blob(own[0])
    return b, (v - own[0].vram if b else None)

def struct_fits(pl, tb, toff):
    """a struct type for a pointer's target only where the bytes there hold its pointers (NULL, an N64 RAM address or
    a segmented one): a pointer read past the end of an array elsewhere must not retype what follows it"""
    _, el, es = pl
    if len(el) < 2:
        return True
    for oo, kk, ss, qq in el:
        if kk == 'p' and toff + oo + 4 <= len(tb.data):
            x = struct.unpack_from('>I', tb.data, toff + oo)[0]
            if not (x == 0 or RAM_LO <= x < RAM_HI or x >> 24 < 0x10):
                return False
    return True

def propagate():
    changed = True
    rounds = 0
    while changed and rounds < 50:
        changed = False; rounds += 1
        for key, b in list(blobs.items()):
            if b.kind == 'bss':
                continue
            offs = sorted(b.labels)
            for i, o in enumerate(offs):
                name = b.labels[o]
                t = types.get(name)
                if t is None or t[0] is None:
                    continue
                end = offs[i + 1] if i + 1 < len(offs) else len(b.data)
                for fo, kind, sz, pt in expand(t[0], o, end, t[1], b.data):
                    p = o + fo
                    if kind == 'g' and p + 8 <= len(b.data):
                        v = gfx_addr(b.data, p)
                        op = b.data[p]
                        if v is None or op not in (G_DL, G_RDPHALF_1, G_VTX, G_MTX, G_SETTIMG):
                            continue
                        pt = {G_DL: 'hint:gfx', G_RDPHALF_1: 'hint:gfx', G_VTX: 'hint:vtx', G_MTX: 'hint:mtx',
                              G_SETTIMG: 'hint:image'}[op]
                        p += 4
                    elif kind == 'P' and pt is None and p + 4 <= len(b.data):
                        pt = animcmd_hint(b.data, p)
                        if pt is None:
                            continue
                    elif kind not in 'pP' or pt is None or p + 4 > len(b.data):
                        continue
                    if pt == 'hint:worldgfx':
                        fn = str(b.relocs.get(p + 0xC, ''))
                        pt = 'hint:tree' if re.search(r'Type[BD]', fn) else 'hint:payload'
                    v = struct.unpack('>I', bytes(b.data[p:p + 4]))[0]
                    if p in b.relocs:
                        # a symbol in the decomp's data: its target is typed through it all the same
                        tb, toff = reloc_target(b.relocs[p], v, Ctx(b.c))
                    else:
                        tb, toff = blob_at(v, Ctx(b.c))
                    if tb is None or tb.kind == 'bss':
                        continue
                    pl, pr = hinted(pt, tb, toff)
                    if pl is None:
                        continue
                    if pr == 3 and not isinstance(pt, str) and not struct_fits(pl, tb, toff):
                        continue
                    lab = tb.labels.get(toff)
                    if lab is None:
                        # (the VPK0 segments share one VRAM and have no ROM address: their name tells them apart)
                        lab = f'__p_{tb.c.vram + toff:X}_' + (tb.label[len('__vpk_'):] if tb.kind == 'vpk'
                                                              else f'{tb.c.rom or 0:X}')
                        tb.labels[toff] = lab
                        changed = True
                    if lab not in types or (lab in label_prio and pr > label_prio[lab]):
                        types[lab] = (pl, 0); label_prio[lab] = pr; changed = True
                        if os.environ.get('RELINK_WHY') == lab:
                            print('relink: %s typed (prio %d) from %s+0x%X (%s, %s)' % (lab, pr, name, p - o, kind, pt),
                                  file=sys.stderr)

# Types reach labels through pointers, round by round; arrays end at the next label, and labels appear as rounds go.
# A pointer read past an array's real end in an early round (before the label that ends it existed) types what it
# points at for good, so the propagation runs again from the declared types alone over the labels found, until no
# label is added.
base_types = dict(types)
for _pass in range(6):
    nlab = sum(len(b.labels) for b in blobs.values())
    types.clear(); types.update(base_types); label_prio.clear()
    propagate()
    if sum(len(b.labels) for b in blobs.values()) == nlab:
        break

# A pointer left as an N64 number because the address is in several segments' chunks (a table in app_render that
# the camera check's photo re-render reads for whichever level the photo is from; a level's pointer into a Pokemon
# model the level DMAs in): each candidate segment's native address for it, written in at run time when that
# segment is loaded (hh_snap.c's snap_rawfix_load, from dmaLoadOverlay, dmaReadVPK0 and dmaReadRom).
rawfixes = []    # (site expr, target expr, segment ROM start, segment VRAM start, segment VRAM end)
_seginfo = {}
def seginfo():
    """segment -> (VRAM start, size, ROM start), from its chunks (the map's section lines miss the names too long
    for their column; the chunks' seg has them)"""
    if not _seginfo:
        lo = {}
        for c in chunks:
            if c.rom is None or c.kind.startswith('.bss'):
                continue
            a = lo.setdefault(c.seg, [c.vram, c.vram + c.size, c.rom])
            if c.vram < a[0]:
                a[0], a[2] = c.vram, c.rom
            a[1] = max(a[1], c.vram + c.size)
        for k, (v0, v1, r) in lo.items():
            # the linker's own symbols where there are (a chunk of a wrapped section name has its ROM from the one before)
            rs, vs = elfsym.get(k + '_ROM_START'), elfsym.get(k + '_VRAM')
            if rs is not None and vs is not None:
                r, v0 = rs[0], vs[0]
            _seginfo[k] = (v0, v1 - v0, r)
    return _seginfo
def rawfix(b, p, v):
    if not b.label or not RAWFIX_SITES.match(b.c.osec):
        return
    for c in chunks_at(v):
        if not RAWFIX_SEGS.match(c.seg):
            continue
        if c.rom is None or c.kind.startswith('.bss'):
            continue
        sec = seginfo().get(c.seg)
        if sec is None:
            continue
        if (c.file.endswith('.bin.o') or '/asm/data/' in c.file) and (c.file, c.vram) not in blobs:
            continue   # data no relinked pointer reaches: not linked in (no new blobs from here)
        expr = native_name_at(c, v)
        if expr:
            rawfixes.append((f'{b.label} + 0x{p:X}', expr, sec[2], sec[0], sec[0] + sec[1]))
            if RAWLOG:
                print('relink: rawfix %s+0x%X = 0x%08X -> %s (%s)' % (b.label, p, v, expr, c.seg), file=sys.stderr)
RAWLOG = os.environ.get('RELINK_RAWLOG')   # list each pointer left as an N64 number, with the chunks at its address
TEXCHECK = os.environ.get('RELINK_TEXCHECK')   # list the texture images a type converted (they must stay bytes)
kinds_at = {}
tex_refs = []
# ---------------------------------------------------------------- emit blobs (pointer targets may add bins)
os.makedirs(os.path.join(GEN, 'data'), exist_ok=True)
done = set()
emitted = []
stats = defaultdict(int)
while True:
    todo = [k for k in blobs if k not in done]
    if not todo:
        break
    for key in todo:
        done.add(key)
        b = blobs[key]
        data = b.data
        n = len(data)
        nat = bytearray(data)             # bytes in host order
        rel = dict(b.relocs)              # offset -> expr
        typed = bytearray(n)              # 1 where a type decided the bytes
        offs = sorted(b.labels)
        for i, o in enumerate(offs):
            name = b.labels[o]
            end = offs[i + 1] if i + 1 < len(offs) else n
            t = types.get(name)
            if t is None:
                continue
            lay, size = t
            if lay is None:
                continue
            lay = expand(lay, o, end, size, data)
            stats['typed'] += 1
            for fo, kind, sz, _pt in lay:
                p = o + fo
                if p + sz > n:
                    break
                if any(typed[p:p + sz]):
                    # a struct of an earlier label already covers these bytes (a WorldSetup whose fog distances the
                    # decomp also names as a word, D_8011B924): its member types stand
                    continue
                typed[p:p + sz] = b'\1' * sz
                if kind == 'b':
                    # bytes by their C type (a font's glyphs, an image): a word spimdisasm took for an address (80 2F
                    # 00 00, 0E 00 00 00) is four bytes all the same; relocated, letters of the text had stray dots
                    for q in range(p & ~3, p + sz, 4):
                        if q in rel and all(typed[q:q + 4]):
                            if RAWLOG:
                                print('relink: bytes, not an address: %s+0x%X %s (%s)' % (name, q - o, rel[q], bytes(data[q:q + 4]).hex()), file=sys.stderr)
                            del rel[q]; stats['byte_words'] += 1
                if TEXCHECK:
                    kinds_at[(key, p)] = kind + str(sz) + ':' + name
                if kind == 's':
                    nat[p:p + sz] = data[p:p + sz][::-1]
                elif kind == 'n':
                    # an N64 address kept as the number, even where the decomp's data names a symbol there (splat
                    # labels the address with whatever overlay data sits at it)
                    nat[p:p + 4] = data[p:p + 4][::-1]
                    rel.pop(p, None)
                elif kind == 'g':
                    if TEXCHECK and data[p] == 0xFD:
                        tex_refs.append((name, struct.unpack_from('>I', data, p + 4)[0], b.c.osec))
                    nat[p:p + 4] = data[p:p + 4][::-1]
                    nat[p + 4:p + 8] = data[p + 4:p + 8][::-1]
                    v = gfx_addr(data, p)
                    if v is not None and RAM_LO <= v < RAM_HI and p + 4 not in b.relocs:
                        expr = resolve_ptr(v, Ctx(b.c))
                        if expr:
                            rel[p + 4] = expr; stats['ptr'] += 1
                        else:
                            stats['ptr_raw'] += 1
                            rawfix(b, p + 4, v)
                elif kind in 'pP':
                    if p in b.relocs:
                        continue
                    v = struct.unpack('>I', bytes(data[p:p + 4]))[0]
                    expr = resolve_ptr(v, Ctx(b.c))
                    if expr:
                        rel[p] = expr; stats['ptr'] += 1
                    else:
                        nat[p:p + 4] = data[p:p + 4][::-1]
                        if v and RAM_LO <= v < RAM_HI:
                            stats['ptr_raw'] += 1
                            rawfix(b, p, v)
                            if RAWLOG:
                                print('relink: raw %s+0x%X (%s) -> 0x%08X: %s' % (name, p - o, b.c.osec, v,
                                      ' '.join(sorted(set(c.osec for c in chunks_at(v)))) or '-'), file=sys.stderr)
        # a word the decomp's data names by a symbol left as an N64 number (an extern in the RAM window, such as the
        # start of a Pokemon's hd model: the code DMAs to it): the native copy per segment, as for the raw pointers
        for rp, rexpr in b.relocs.items():
            rm = re.fullmatch(r'\s*([A-Za-z_][A-Za-z0-9_]*)\s*(?:\+\s*(0x[0-9A-Fa-f]+|\d+))?\s*', str(rexpr))
            if rm and rm[1] in unres_set and rp + 4 <= n:
                rawfix(b, rp, struct.unpack('>I', bytes(data[rp:rp + 4]))[0])
        if b.kind == 'asm':
            # untyped asm data: words in host order (words, floats, pointers)
            for p in range(0, n - 3, 4):
                if not any(typed[p:p + 4]) and p not in rel:
                    nat[p:p + 4] = data[p:p + 4][::-1]
        if b.c.seg in RESET_SEGS:
            # an overlay the N64 loads afresh each time: hh_snap.c puts these sections back at each load (ovl.py)
            lines = ['.section .hhovl_%s_%s,"aw",%%%s' % (b.c.seg, 'bss' if b.kind == 'bss' else 'data',
                                                         'nobits' if b.kind == 'bss' else 'progbits'), '.balign 16']
        else:
            lines = ['.section .bss' if b.kind == 'bss' else '.section .data', '.balign 16']
        if b.label:
            lines.append(f'.globl {b.label}\n{b.label}:')
        p = 0
        lab_at = b.labels
        while p < n:
            if p in lab_at:
                nm = lab_at[p]
                lines.append(f'.globl {nm}\n.type {nm},%object\n{nm}:')
            if b.kind == 'bss':
                q = min([o for o in lab_at if o > p] + [n])
                lines.append(f'.space {q - p}'); p = q; continue
            if p in rel:
                lines.append(f'.long {rel[p]}'); p += 4; continue
            q = p + 1
            while q < n and q not in rel and q not in lab_at and q - p < 32:
                q += 1
            lines.append('.byte ' + ','.join(str(x) for x in nat[p:q]))
            p = q
        fn = os.path.join(GEN, 'data', f'{len(emitted):04d}.s')
        open(fn, 'w').write('\n'.join(lines) + '\n')
        emitted.append(fn)

if TEXCHECK:
    for name, v, ctx in tex_refs:
        tb, toff = blob_at(v, ctx)
        if tb is None:
            continue
        k = kinds_at.get(((tb.c.file, tb.c.vram), toff))
        if k and not k.startswith('b'):
            print('relink: texture %08X (from %s) typed %s' % (v, name, k), file=sys.stderr)
rf = ['.section .rodata', '.balign 4', '.globl hh_rawfix_table', 'hh_rawfix_table:']
for site, tgt, rom, v0, v1 in sorted(set(rawfixes), key=lambda x: (x[2], x[0])):
    rf.append(f'.long {site}, {tgt}, 0x{rom:X}, 0x{v0:X}, 0x{v1:X}')
rf += ['.globl hh_rawfix_count', 'hh_rawfix_count:', f'.long {len(set(rawfixes))}']
fn = os.path.join(GEN, 'data', 'rawfix.s')
open(fn, 'w').write('\n'.join(rf) + '\n')
emitted.append(fn)
open(os.path.join(GEN, 'syms.ld'), 'w').write('\n'.join(out) + '\n')
open(os.path.join(GEN, 'data.list'), 'w').write('\n'.join(emitted) + '\n')
for s in unres:
    print('relink: in the N64 RAM window:', s, file=sys.stderr)
print(f'relink: {len(out) - 1} symbols, {len(blobs)} blobs, {len(types)} typed externs, '
      f'{stats["typed"]} typed labels, {stats["ptr"]} pointers relinked, {stats["ptr_raw"]} left as N64 numbers, '
      f'{len(unres)} in the RAM window, {len(set(rawfixes))} fixups for them by segment', file=sys.stderr)
