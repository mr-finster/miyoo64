#!/usr/bin/env python3
"""ROM data compiled into the game's code (actor overlays' and the code segment's textures, the debug font...): the
decompilation builds them from the ROM, so the executable that ships must not carry them.

Every data symbol of the Miyoo executable whose bytes are exactly the ROM's bytes for that symbol (found by name and
size in the matching N64 ELF; its place in the ROM from its segment's vram/vrom) is zeroed in the shipped file, and an
entry {address, size (bit 31: in read-only data), offset in the data pack, CRC-32} goes into hh_embed_table (hh/src/hh_mm.c), which the game reads
at boot to copy the bytes back from the data pack (the decompressed ROM's layout, where code and overlays are the
ROM's bytes). The arrays stay where they are, so the layout (and save states) do not change; the table holds no ROM
data. A PERSONAL build need not be stripped: its arrays are then copied over with the same bytes.

  mm_embed.py list  <miyoo elf> <n64 elf> <pack>                       the entries, and what they cover
  mm_embed.py strip <miyoo elf> <n64 elf> <pack> <in exe> <out exe>    <in exe>: the stripped executable
  mm_embed.py check <miyoo elf> <shipped exe> <decompressed rom>       no 32-byte window of the ROM left in any
                                                                       texture, palette or font of the shipped file
"""
import struct
import subprocess
import sys
import zlib
import csv
import hashlib

TC = "" if sys.argv[1:2]==["check"] or sys.argv[3:4]==["PAL11"] else "/opt/miyoomini-toolchain/usr/bin/arm-linux-gnueabihf-"
TABLE = "hh_embed_table"
MAGIC = b"HHEM"
MAXN = 4096  # entries hh_embed_table has room for (hh_mm.c)


def nm(elf, tool):
    out = subprocess.run([tool, "-S", "--defined-only", elf], capture_output=True, text=True, check=True).stdout
    syms = []
    for line in out.splitlines():
        p = line.split()
        if len(p) == 4:
            syms.append((int(p[0], 16), int(p[1], 16), p[2], p[3]))
        elif len(p) == 3:
            syms.append((int(p[0], 16), 0, p[1], p[2]))
    return syms


def sections(elf):
    """(name, addr, file offset, size, type) of every allocated section"""
    out = subprocess.run([TC + "readelf", "-SW", elf], capture_output=True, text=True, check=True).stdout
    res = []
    for line in out.splitlines():
        line = line.replace("[ ", "[")
        p = line.split()
        if len(p) > 7 and p[0].startswith("[") and p[0] != "[Nr]":
            try:
                res.append((p[1], int(p[3], 16), int(p[4], 16), int(p[5], 16), p[2]))
            except ValueError:
                pass
    return res


def file_off(secs, addr, size):
    for name, a, off, sz, typ in secs:
        if typ != "NOBITS" and a <= addr and addr + size <= a + sz and a != 0:
            return off + addr - a, name
    return None, None


def pal_entries(elf, pk):
    """Match complete ARM arrays in the validated PAL pack, without an N64 ELF.
    A sampled word narrows the search. Only exact full-byte matches are eligible.
    """
    import numpy as np
    raw = open(elf, "rb").read()
    secs = sections(elf)
    words = np.frombuffer(pk, "<u8")
    index = words.argsort(kind="stable")
    sorted_words = words[index]
    out = []
    for addr, size, kind, name in nm(elf, TC + "nm"):
        if kind not in "dDrR" or size < 32 or name == TABLE:
            continue
        off, sec = file_off(secs, addr, size)
        if off is None or sec not in (".rodata", ".game_data", ".data"):
            continue
        data = raw[off:off+size]
        if len(set(data)) < 2:
            continue
        # The most varied word generally avoids long runs of transparent pixels.
        i = max(range(0, size-7, 8), key=lambda k: len(set(data[k:k+8])))
        key = np.frombuffer(data[i:i+8], "<u8")[0]
        lo = sorted_words.searchsorted(key)
        hi = sorted_words.searchsorted(key, side="right")
        if hi-lo > 512:
            offsets = [pk.find(data)]
        else:
            offsets = (int(j)*8-i for j in index[lo:hi])
        for pos in offsets:
            if pos >= 0 and pk[pos:pos+size] == data:
                out.append((addr,size,pos,zlib.crc32(data)&0xffffffff,name,sec))
                break
    return out


def entries(elf, n64elf, pack):
    pk = open(pack, "rb").read()
    if n64elf == "PAL11":
        return pal_entries(elf,pk)
    n64 = nm(n64elf, TC + "nm")
    seg = {}
    for a, sz, t, name in n64:
        if name.startswith("_") and name.endswith("SegmentStart"):
            seg.setdefault(name[1:-len("SegmentStart")], {})["vram"] = a
        elif name.startswith("_") and name.endswith("SegmentEnd") and not name.endswith("BssEnd"):
            seg.setdefault(name[1:-len("SegmentEnd")], {})["vend"] = a
        elif name.startswith("_") and name.endswith("SegmentRomStart"):
            seg.setdefault(name[1:-len("SegmentRomStart")], {})["rom"] = a
    segs = [(v["vram"], v["vend"], v["rom"], k) for k, v in seg.items() if {"vram", "vend", "rom"} <= v.keys() and v["vend"] > v["vram"] >= 0x80000000]
    byname = {}
    for a, sz, t, name in n64:
        if sz >= 32 and t in "dDrRtTbB":
            byname.setdefault((name, sz), []).append(a)
    secs = sections(elf)
    data = open(elf, "rb").read()
    out = []
    for a, sz, t, name in nm(elf, TC + "nm"):
        if sz < 32 or t not in "dDrR" or (name, sz) not in byname:
            continue
        fo, sec = file_off(secs, a, sz)
        if fo is None:
            continue
        mine = data[fo:fo + sz]
        if len(set(mine)) < 4:
            continue
        for va in byname[(name, sz)]:
            src = next(((va - s + r) for s, e, r, k in segs if s <= va and va + sz <= e), None)
            if src is not None and pk[src:src + sz] == mine:
                out.append((a, sz, src, zlib.crc32(mine) & 0xFFFFFFFF, name, sec))
                break
    return out


def pointer_words(obj, section, size):
    """Where a generated structure holds pointers (its object's relocations): the linker's addresses, not ROM data."""
    from mm_pin_ld import elf_sections
    sections = elf_sections(obj)
    (length, _, _, _), = sections[section]
    if length != size or ".rela" + section in sections:
        raise ValueError(f"{section}: unexpected input or relocation layout")
    pointers = set()
    for _, rel, _, _ in sections.get(".rel" + section, []):
        for at, info in struct.iter_unpack("<II", rel):
            if info & 255 != 2 or at % 4 or at >= size or at in pointers:
                raise ValueError(f"{section}: expected aligned R_ARM_ABS32")
            pointers.add(at)
    return pointers


def without_pointers(native, pointers):
    """For the ledger's SHA-256: the addresses change with every link, the rest does not."""
    out = bytearray(native)
    for at in pointers:
        out[at:at+4] = bytes(4)
    return bytes(out)


def zapd_ranges(obj, section, kind, native, packed):
    """Restore a complete generated structure except for ARM pointer relocations."""
    import rom_scan
    size = len(native)
    stride = {"u64": 8, "AnimatedMatTexScrollParams": 4, "Vtx": 16, "Gfx": 8, "Vec3s": 6, "SurfaceType": 8, "CollisionHeader": 44,
              "AnimationHeader": 16, "AnimatedMaterial": 8}[kind]
    if not size or size % stride or size % 4 or len(packed) != size:
        raise ValueError(f"{section}: unexpected {kind} dimensions")
    pointers = pointer_words(obj, section, size)
    views = [perm(packed) for perm in
             (bytes, rom_scan.swap16, rom_scan.swap32, rom_scan.shape211, rom_scan.shape112)]
    start = 0
    while start < size:
        if start in pointers:
            start += 4
            continue
        stop = start
        for order, view in enumerate(views):
            end = start
            while end < size and end not in pointers and view[end:end+4] == native[end:end+4]:
                end += 4
            if end > stop:
                stop, method = end, order
        if stop == start:
            raise ValueError(f"{section}+{start:#x}: no exact PAL word")
        yield start, stop, method
        start = stop


def local_statics(rows, by_name, native):
    """The input section each ledger row means. GCC numbers a function's own static arrays (.rodata.sVecScales.36935), and
    any change to a header moves the numbers: those are found again by object, name and bytes, every row of a name by its
    SHA-256, equal ones in their order. Other names stay as they are."""
    import re
    stem = lambda name: re.fullmatch(r"(.*)\.(\d+)", name)
    wanted = {}
    for row in rows:
        if stem(row["input_section"]):
            wanted.setdefault((row["object"], row["input_section"]), []).append(row)
    number = lambda key: int(stem(key[1])[2])
    linked = {}
    for key in by_name:
        if stem(key[1]):
            linked.setdefault((key[0], stem(key[1])[1]), []).append(key)
    found, used = {}, set()
    for key in sorted(wanted, key=number):
        for cand in sorted(linked.get((key[0], stem(key[1])[1]), []), key=number):
            if cand in used or len(by_name[cand]) != 1:
                continue
            addr, length = by_name[cand][0]
            if all(int(r["input_offset"], 0) + int(r["size"], 0) <= length and
                   hashlib.sha256(native(addr + int(r["input_offset"], 0), int(r["size"], 0))).hexdigest() == r["sha256"]
                   for r in wanted[key]):
                found[key] = cand[1]
                used.add(cand)
                break
        else:
            raise ValueError(f"{key[1]} of {key[0]}: no local array with these bytes")
    return found


def reviewed_ranges(elf, pack, ledger, link_map):
    """Verify each additional native range against its local PAL pack source."""
    from mm_pin_ld import read_map
    data = open(elf, "rb").read()
    pk = open(pack, "rb").read()
    secs = sections(elf)
    _, inputs = read_map(link_map)
    by_name = {}
    for output, name, addr, size, obj in inputs:
        if size and output in (".rodata", ".data", ".game_data"):
            by_name.setdefault((obj, name), []).append((addr, size))
    def native_bytes(addr, size):
        off, _ = file_off(secs, addr, size)
        return b"" if off is None else data[off:off+size]
    with open(ledger, newline="") as stream:
        rows = list(csv.DictReader(stream, delimiter="\t"))
        found = local_statics(rows, by_name, native_bytes)
        for row in rows:
            row["input_section"] = found.get((row["object"], row["input_section"]), row["input_section"])
            within, size, pos = (int(row[key], 0) for key in ("input_offset", "size", "pack_offset"))
            slot, = by_name[row["object"], row["input_section"]]
            addr = slot[0] + within
            if not 0 <= within <= slot[1] - size:
                raise ValueError(f"reviewed range exceeds linker input section {row['input_section']}")
            off, sec = file_off(secs, addr, size)
            if off is None or sec not in (".rodata", ".data", ".game_data") or not 0 < size < 1 << 28:
                raise ValueError(f"invalid reviewed ELF range {addr:#x}")
            if row["transform"].startswith("zapd:"):
                from pathlib import Path
                obj = Path(elf).parents[2] / row["object"]
                native = data[off:off+size]
                if (within or size != slot[1] or pos % 4 or not 0 <= pos <= len(pk) - size
                        or hashlib.sha256(without_pointers(native, pointer_words(obj, row["input_section"], size))).hexdigest() != row["sha256"]):
                    raise ValueError(f"invalid ZAPD input {row['input_section']}")
                kind = row["transform"].split(":")[1]
                for lo, hi, method in zapd_ranges(obj, row["input_section"], kind, native, pk[pos:pos+size]):
                    yield (addr + lo, hi - lo, pos + lo, zlib.crc32(native[lo:hi]),
                           row["input_section"], sec, method)
                continue
            order = int(row["transform"], 0)
            if order not in range(7) or not 0 <= pos <= len(pk) - size or (order and ((pos + size + 3) & ~3) > len(pk)):
                raise ValueError(f"invalid reviewed pack range {pos:#x}")
            if order == 5 and (row["input_section"] != ".data.sOcarinaSongNotes" or
                               pos != 0xdb3994 + within or slot[1] != 3840):
                raise ValueError("unexpected PAL OcarinaNote layout")
            if order == 6 and (row["input_section"] != ".data.sAnimationInfo" or within or size != slot[1] or size % 24 or pos % 4):
                raise ValueError("unexpected AnimationInfo layout")
            def index(at):
                if order == 6:
                    return at ^ (3 if (at - pos) % 24 < 16 or (at - pos) % 24 >= 20 else 0)
                if order == 5:
                    return at ^ int((at & 6) == 6)
                if order == 2:
                    return at ^ 3
                if order == 1 or (order == 3 and not at & 2) or (order == 4 and at & 2):
                    return at ^ 1
                return at
            source = bytes(pk[index(i)] for i in range(pos, pos + size))
            original = data[off:off + size]
            if source != original or hashlib.sha256(original).hexdigest() != row["sha256"]:
                raise ValueError(f"reviewed native data differs at {addr:#x} ({row['input_section']})")
            yield addr, size, pos, zlib.crc32(source), row["input_section"], sec, order


def check(elf, exe, rom):
    import bisect
    import re
    import numpy as np
    M = np.uint64(0x9E3779B97F4A7C15)

    def h4(q):
        x = q[:, 0] * M; x ^= q[:, 1]; x *= M; x ^= q[:, 2]; x *= M; x ^= q[:, 3]; x *= M
        return x
    raw = open(rom, "rb").read()
    n = len(raw) // 32 * 32
    b = np.frombuffer(raw[:n], np.uint8).reshape(-1, 32)
    distinct = 1 + (np.diff(np.sort(b, axis=1).astype(np.int16), axis=1) != 0).sum(1)
    H = np.unique(h4(np.frombuffer(raw[:n], "<u8").reshape(-1, 4)[distinct >= 8]))
    d = open(exe, "rb").read()
    offs = []
    for o in range(8):
        m = (len(d) - o) // 8
        w = np.frombuffer(d[o:o + m * 8], "<u8")
        q = np.stack([w[i:len(w) - 3 + i] for i in range(4)], 1)
        offs += [o + 8 * int(i) for i in np.nonzero(np.isin(h4(q), H))[0]]
    secs = [s for s in sections(exe) if s[1]]
    syms = sorted((a, sz, name) for a, sz, t, name in nm(elf, TC + "nm"))
    starts = [s[0] for s in syms]
    art = re.compile(r"(Tex|TLUT|Tlut|Pal|Font)(_|$|[0-9A-F])")
    bad = {}
    for off in offs:
        for name, a, fo, sz, typ in secs:
            if fo <= off < fo + sz:
                va = a + off - fo
                k = bisect.bisect_right(starts, va) - 1
                if k >= 0 and va < syms[k][0] + max(syms[k][1], 1) and art.search(syms[k][2]):
                    bad[syms[k][2]] = bad.get(syms[k][2], 0) + 1
                break
    print("mm_embed check: %d ROM windows in %s, %d in textures/palettes/fonts" % (len(offs), exe.rsplit("/", 1)[-1], sum(bad.values())))
    for k, v in sorted(bad.items(), key=lambda kv: -kv[1])[:20]:
        print("  %d %s" % (v, k))
    return not bad


def main():
    if sys.argv[1] == "check":
        sys.exit(0 if check(*sys.argv[2:5]) else 1)
    mode, elf, n64elf, pack = sys.argv[1:5]
    ent = [(*entry, 0) for entry in entries(elf, n64elf, pack)]
    if mode == "strip" and len(sys.argv) == 9:
        ent.extend(reviewed_ranges(elf, pack, sys.argv[7], sys.argv[8]))
        # Coalesce only contiguous copies with identical mapping and protection.
        # Each component has already passed its input hash and pack comparison.
        linked_sections = sections(elf)
        linked = open(elf, "rb").read()
        merged = []
        for entry in sorted(ent):
            addr, size, pos, crc, name, section, order = entry
            if merged:
                a, n, p, checksum, label, sec, method = merged[-1]
                if (a + n == addr and p + n == pos and section == sec and method == order
                        and n + size < 1 << 28):
                    # Recover the linked bytes independently of the pack transform.
                    off, _ = file_off(linked_sections, addr, size)
                    checksum = zlib.crc32(linked[off:off+size], checksum)
                    merged[-1] = (a, n + size, p, checksum, label, sec, method)
                    continue
            merged.append(entry)
        ent = merged
    tot = sum(e[1] for e in ent)
    bysec = {}
    for e in ent:
        bysec[e[5]] = bysec.get(e[5], 0) + e[1]
    print("mm_embed: %d arrays, %d bytes the ROM's (%s)" % (len(ent), tot, ", ".join("%s %d" % kv for kv in sorted(bysec.items()))))
    if mode == "list":
        for e in sorted(ent, key=lambda e: -e[1])[:40]:
            print("  %08x %6d pack %08x %s (%s)" % (e[0], e[1], e[2], e[4], e[5]))
        return
    assert mode == "strip"
    src, dst = sys.argv[5:7]
    if len(ent) > MAXN:
        sys.exit("mm_embed: %d entries, the table holds %d" % (len(ent), MAXN))
    tab = [s for s in nm(elf, TC + "nm") if s[3] == TABLE]
    if len(tab) != 1 or tab[0][1] < 8 + 16 * MAXN:
        sys.exit("mm_embed: %s missing or too small" % TABLE)
    out = bytearray(open(src, "rb").read())
    ssecs = sections(src)
    ordered = sorted(ent)
    if any(left[0] + left[1] > right[0] for left, right in zip(ordered, ordered[1:])):
        sys.exit("mm_embed: overlapping source-backed ranges")
    for a, sz, s, crc, name, sec, order in ent:
        fo, _ = file_off(ssecs, a, sz)
        if fo is None:
            sys.exit("mm_embed: %s not in %s" % (name, src))
        out[fo:fo + sz] = bytes(sz)
    blob = MAGIC + struct.pack("<I", len(ent)) + b"".join(
        struct.pack("<4I", a, sz | (order << 28) | (0x80000000 if sc == ".rodata" else 0), s, crc)
        for a, sz, s, crc, n, sc, order in ent)
    fo, _ = file_off(ssecs, tab[0][0], len(blob))
    if fo is None or any(out[fo:fo + len(blob)]):
        sys.exit("mm_embed: %s is not an empty array in %s" % (TABLE, src))
    out[fo:fo + len(blob)] = blob
    open(dst, "wb").write(out)
    print("mm_embed: %s: %d arrays zeroed, the table written" % (dst, len(ent)))


if __name__ == "__main__":
    main()
