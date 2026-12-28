"""MM PAL contexts for the shared exact ROM scanner."""
from bisect import bisect_right
from pathlib import Path
import struct
import subprocess
import zlib

import rom_scan

APP = "App/MajorasMaskPALRC1/"
FR = "guide/translations-fr.tsv"
RECIPE = "mm_recipes.bin"
RECIPE_SHA256 = "41b6bf25cfac8875a0670750bf374a37075334af619b173c65c5da12848a5710"
PACK_SHA256 = "1c886725faae5ae4423edbb0ce449b02a85efada03c3138da9748d28c32c1b44"
def ocarina_lengths(data):
    view = bytearray(data)
    view[6::8], view[7::8] = data[7::8], data[6::8]
    return view

TRANSFORMS = (bytes, rom_scan.swap16, rom_scan.swap32, rom_scan.shape211, rom_scan.shape112, ocarina_lengths)
ELF_DATA = {".rodata", ".data", ".game_data"}
MAX_EMBED = 4096


def recipe_valid(data):
    # This digest was independently reproduced from the pinned PAL ROM and pack.
    # Require the canonical artifact, then also require an exact range rule.
    if rom_scan.sha(data) != RECIPE_SHA256:
        return False
    magic, version, pack_size, dma, crc, op_size, sha = struct.unpack_from("<4s5I40s", data)
    decoder = zlib.decompressobj()
    ops = decoder.decompress(data[64:]) + decoder.flush()
    if (magic, version, pack_size, dma, crc, sha) != (
        b"MMR1", 1, 50655296, 0x1A8D0, 0x7DDDAF65, b"bb4e4757d10727c7584c59c1f2e5f44196e9c293"
    ) or not decoder.eof or decoder.unused_data or len(ops) != op_size:
        return False
    cursor = iter(ops)
    blocks = 0
    for op in cursor:
        blocks += 1
        if op == 57:
            if not all(word in (*range(25), 27) for word in (next(cursor, -1), next(cursor, -1))):
                return False
        elif op > 56:
            return False
    return blocks * 8 == pack_size


def tsv_context(data, start, end):
    line_start = data.rfind(b"\n", 0, start) + 1
    line_end = data.find(b"\n", start)
    if line_end < 0:
        line_end = len(data)
    if end > line_end:
        return None
    cols = data[line_start:line_end].split(b"\t")
    key = cols[0].decode("utf-8")
    if len(cols) != 8:
        return None
    offset = line_start
    for col, value in enumerate(cols):
        if offset <= start < end <= offset + len(value):
            if col in (2, 4, 6):
                return f"fr:{key}:field{col + 1}+{start - offset}"
            return None
        offset += len(value) + 1
    return None


def context(row, data, locator=None):
    if row["file"] == APP + FR:
        return tsv_context(data, row["first"], row["end"])
    if row["file"] == APP + RECIPE and 64 <= row["first"] < row["end"] <= len(data):
        return f"recipe:zlib+{row['first'] - 64:#x}"
    if row["file"] == APP + "mm" and locator:
        left, right = locator(row["first"]), locator(row["end"] - 1)
        return f"elf:{left}..{right}"
    return None


def load_policy(path):
    rules = {}
    for lineno, line in enumerate(path.read_text().splitlines(), 1):
        if not line or line.startswith("#"):
            continue
        key, digest, justification = line.split("\t")
        if len(bytes.fromhex(digest)) != 32 or not justification.strip() or (key, digest) in rules:
            raise ValueError(f"{path}:{lineno}: invalid or duplicate review entry")
        rules[key, digest] = justification
    return rules


def merge_verified_ranges(ranges):
    """Join touching verified spans; never bridge an uncovered byte."""
    merged = []
    for start, end, reason in sorted(ranges):
        if start >= end or (merged and start < merged[-1][1]):
            raise ValueError("invalid or overlapping ELF review ranges")
        if merged and start == merged[-1][1]:
            old_start, _, reasons = merged.pop()
            merged.append((old_start, end, reasons | {reason}))
        else:
            merged.append((start, end, {reason}))
    return [(start, end, next(iter(reasons)) if len(reasons) == 1 else
             "fully covered by adjacent verified ranges: " + "; ".join(sorted(reasons)))
            for start, end, reasons in merged]


class Review:
    def __init__(self, path, elf_path, pack_path, link_map=None):
        self.link_map = link_map
        self.rules = load_policy(path)
        self.pack = pack_path.read_bytes()
        if rom_scan.sha(self.pack) != PACK_SHA256:
            raise ValueError("review requires the canonical reconstructed PAL pack")
        self.elf = elf_path.read_bytes()
        self.locate, self.sections, _ = rom_scan.elf_locator(self.elf)
        symbols = subprocess.check_output(["readelf", "-Ws", elf_path], text=True)
        tables = [line.split()[1:3] for line in symbols.splitlines()
                  if line.split()[-1:] == ["hh_embed_table"]]
        if len(tables) != 1:
            raise ValueError("expected one loader table symbol")
        self.table_addr, self.table_size = int(tables[0][0], 16), int(tables[0][1])
        self.symbols = {}
        self.profiles = set()
        for line in symbols.splitlines():
            fields = line.split()
            if len(fields) >= 8 and fields[0].endswith(":") and (fields[6].isdigit() or fields[6] == "ABS"):
                addr, size, name = int(fields[1], 16), int(fields[2], 0), fields[7]
                if name in ("gActorOverlayTable", "sActorOvl", "sEffectOvl", "guide_settings_package", "hint_stage") or name.startswith("__hhovl_"):
                    self.symbols[name] = (addr, size)
                if name.startswith(("palController0.", "palController1.",
                                    "gTitleScreenControllerNotConnectedText", "gTitleScreenInsertControllerText")):
                    self.symbols[name] = (addr, size)
                if fields[3] == "OBJECT" and name.endswith("_Profile"):
                    self.profiles.add(addr)
        self.verified_elf = None
        self.zeros = []
        self.checked_recipe = None

    def establish_elf(self, data, sections):
        """Check source-backed zero ranges and the loader table's reserved space."""
        def file_offset(addr, size, allowed):
            for name in allowed:
                if name in sections:
                    base, off, limit = sections[name]
                    if base <= addr and addr + size <= base + limit:
                        return off + addr - base
            raise ValueError(f"unmapped allocated ELF range {addr:#x}+{size:#x}")

        def locator(off):
            for name, (addr, start, size) in sections.items():
                if start <= off < start + size and name in self.sections:
                    ref_addr, ref_off, ref_size = self.sections[name]
                    if addr == ref_addr and size == ref_size and addr:
                        return self.locate(ref_off + off - start)
                    return f"{name}+{off - start}"
            return "gap"

        self.locator = locator
        table = file_offset(self.table_addr, self.table_size, {".data"})
        if self.table_size != 8 + 16 * MAX_EMBED or data[table:table + 4] != b"HHEM":
            raise ValueError("missing or unexpected HHEM table")
        count = struct.unpack_from("<I", data, table + 4)[0]
        if not 0 < count <= MAX_EMBED:
            raise ValueError("invalid HHEM count")
        end = table + 8 + 16 * count
        if any(data[end:table + self.table_size]):
            raise ValueError("unused HHEM entries must be zero")
        ranges = [(end, table + self.table_size, "unused HHEM loader slots")]
        views = [None] * len(TRANSFORMS)
        views[0] = self.pack
        for addr, flags, source, crc in struct.iter_unpack("<4I", data[table + 8:end]):
            size = flags & 0x0FFFFFFF
            method = flags >> 28 & 7
            off = file_offset(addr, size, ELF_DATA)
            if not size or method > 6 or source + size > len(self.pack):
                raise ValueError("invalid HHEM data range")
            if method == 5:
                if not (0xdb3994 <= source and source + size <= 0xdb3994 + 3840 and
                        self.locate(self.sections[".game_data"][1] + addr - self.sections[".game_data"][0])
                        == f".game_data/sOcarinaSongNotes+{source - 0xdb3994}"):
                    raise ValueError("unexpected OcarinaNote destination")
            if method == 6:
                if size % 24 or source % 4 or self.locate(self.sections[".game_data"][1] + addr - self.sections[".game_data"][0]).split("+")[0] != ".game_data/sAnimationInfo":
                    raise ValueError("unexpected AnimationInfo destination")
                raw = self.pack[source:source + size]
                contents = b"".join(raw[i:i+4][::-1] if i % 24 != 16 else raw[i:i+4] for i in range(0, size, 4))
            elif views[method] is None:
                views[method] = TRANSFORMS[method](self.pack)
            if method != 6:
                contents = views[method][source:source + size]
            # Ref output offsets can differ after strip.
            for name in ELF_DATA:
                base, ref_off, length = self.sections[name]
                if base <= addr and addr + size <= base + length:
                    ref = ref_off + addr - base
                    break
            else:
                raise ValueError("HHEM address missing from the linked ELF")
            if (any(data[off:off + size]) or zlib.crc32(contents) != crc or
                    contents != self.elf[ref:ref + size]):
                raise ValueError("HHEM entry does not restore its linked bytes")
            if off < table + self.table_size and table < off + size:
                raise ValueError("HHEM data overlaps its descriptor table")
            ranges.append((off, off + size, "verified runtime extraction destination"))
        for before, after in ((".eh_frame", ".init_array"), (".ARM.exidx", ".init_array")):
            if before not in sections or after not in sections:
                continue
            _, start, size = sections[before]
            _, finish, _ = sections[after]
            start += size
            # Only linker padding between these exact neighbouring sections.
            if (0 < finish - start <= 0x10000 and not any(data[start:finish]) and
                    not any(start <= off < finish and limit
                            for _, off, limit in sections.values())):
                ranges.append((start, finish, f"ELF alignment padding {before} to {after}"))
                break
        ranges.extend(self.guide_initializers(data, sections, file_offset))
        ranges.extend(self.controller_pointers(data, sections, file_offset))
        ranges.extend(self.got_alignment(data, sections))
        ranges.extend(self.linker_tables(data, sections, file_offset))
        ranges.extend(self.adjacent_fill(data, sections, ranges))
        self.zeros = merge_verified_ranges(ranges)
        self.zero_starts = [a for a, _, _ in self.zeros]
        self.verified_elf = data

    def guide_initializers(self, data, sections, file_offset):
        """The guide's own package buffer and adjacent hint-stage initializer."""
        package = self.symbols.get("guide_settings_package")
        stage = self.symbols.get("hint_stage")
        if not package or not stage or package[1] != 64 or stage != (package[0] + 64, 4):
            return []
        addr = package[0]
        off = file_offset(addr, 68, {".data"})
        base, ref, size = self.sections[".data"]
        if not base <= addr or addr + 68 > base + size:
            return []
        expected = b"standard\0".ljust(64, b"\0") + struct.pack("<I", 1)
        if data[off:off + 68] != expected or self.elf[ref + addr - base:ref + addr - base + 68] != expected:
            return []
        return [(off, off + 68, "guide package buffer and hint stage: verified source initializers")]

    def got_alignment(self, data, sections):
        """Check the exact small section-alignment gaps in both ELFs."""
        result = []
        for before, after in ((".got", ".data"), (".data", ".game_data")):
            if not all(name in sections and name in self.sections for name in (before, after)):
                continue
            a, start, size = sections[before]
            b, end, length = sections[after]
            ra, rstart, rsize = self.sections[before]
            rb, rend, rlength = self.sections[after]
            left, refleft = start + size, rstart + rsize
            if ((a, size, b, length) != (ra, rsize, rb, rlength) or
                    not 0 < end - left <= 64 or end - left != rend - refleft or
                    any(data[left:end]) or any(self.elf[refleft:rend]) or
                    any(left <= off < end and extent for _, off, extent in sections.values()) or
                    any(refleft <= off < rend and extent for _, off, extent in self.sections.values())):
                continue
            result.append((left, end, f"ELF zero alignment padding {before} to {after}"))
        return result

    def controller_pointers(self, data, sections, file_offset):
        """Two adjacent PAL-language pointer arrays, checked against linker symbols."""
        tables = []
        for prefix in ("palController0.", "palController1."):
            matches = [v for k, v in self.symbols.items() if k.startswith(prefix)]
            if len(matches) != 1 or matches[0][1] != 16:
                return []
            tables.append(matches[0][0])
        if tables[1] != tables[0] + 16:
            return []
        names = ["gTitleScreen" + stem + suffix + "Tex"
                 for stem in ("ControllerNotConnectedText", "InsertControllerText")
                 for suffix in ("", "GER", "FRA", "ESP")]
        if any(name not in self.symbols for name in names):
            return []
        addr = tables[0]
        off = file_offset(addr, 32, {".rodata"})
        base, ref, length = self.sections[".rodata"]
        if not base <= addr or addr + 32 > base + length:
            return []
        expected = struct.pack("<8I", *(self.symbols[name][0] for name in names))
        if data[off:off + 32] != expected or self.elf[ref + addr - base:ref + addr - base + 32] != expected:
            return []
        return [(off, off + 32, "PAL controller language arrays: verified linker target pointers")]

    def adjacent_fill(self, data, sections, ranges):
        """Only zero linker fills directly touching independently verified ranges."""
        import re
        if self.link_map is None:
            return []
        rows = re.findall(rb"^ \*fill\*\s+(0x\w+)\s+(0x\w+) *$", self.link_map.read_bytes(), re.M)
        digest = rom_scan.sha(b"\n".join(a + b" " + z for a, z in rows))
        if digest not in ("e8aff81a6925a78d380e923211e9f886fe93f5d191c58509689b30d9274ff503",
                          "0ce1a0d89fa62a88f4d42e3878d428a5d7b09321f53707fdccb5563db573b96f"):
            raise ValueError("unreviewed ARM linker fill layout")
        reason = "verified zero linker fill adjacent to a verified range"
        starts = {a for a, b, _ in ranges}
        ends = {b for a, b, _ in ranges}
        result = []
        for address, length in rows:
            addr, size = int(address, 16), int(length, 16)
            for name in ELF_DATA:
                base, offset, limit = sections[name]
                if not (0 < size < 16 and base <= addr and addr + size <= base + limit):
                    continue
                start = offset + addr - base
                if start not in ends and start + size not in starts:
                    continue
                original, ref, extent = self.sections[name]
                if (original, extent) != (base, limit) or any(data[start:start+size]) or any(
                        self.elf[ref+addr-base:ref+addr-base+size]):
                    raise ValueError("unexpected bytes or geometry in alignment fill")
                result.append((start, start + size, reason))
        return result

    def linker_tables(self, data, sections, file_offset):
        counts = {"gActorOverlayTable": 690, "sActorOvl": 690, "sEffectOvl": 39}
        profiles = self.profiles | {0}
        for name, count in counts.items():
            if name not in self.symbols:
                continue
            addr, size = self.symbols[name]
            stride = 32 if name == "gActorOverlayTable" else 24
            if size != count * stride:
                continue
            off = file_offset(addr, size, ELF_DATA)
            for sect in ELF_DATA & self.sections.keys():
                base, ref, length = self.sections[sect]
                if base <= addr and addr + size <= base + length:
                    old = ref + addr - base
                    break
            else:
                continue
            table = data[off:off + size]
            if rom_scan.sha(table) != rom_scan.sha(self.elf[old:old + size]):
                continue
            if name == "gActorOverlayTable":
                valid = all(not any(row[:5]) and row[5] in profiles and
                            row[6] == 0 and row[7] in (0, 1, 2)
                            for row in struct.iter_unpack("<8I", table))
            else:
                valid = True
                base, start, length = sections[".rodata"]
                for ptr, ds, de, bs, be, snap in struct.iter_unpack("<6I", table):
                    if not any((ptr, ds, de, bs, be, snap)):
                        continue
                    if snap or not base <= ptr < base + length:
                        valid = False
                        break
                    index = start + ptr - base
                    stop = data.find(b"\0", index, start + length)
                    if stop < 0:
                        valid = False
                        break
                    label = data[index:stop].decode("ascii", "replace")
                    expected = tuple(self.symbols.get(f"__hhovl_{label}_{key}", (-1, 0))[0]
                                     for key in ("ds", "de", "bs", "be"))
                    if not label.startswith("ovl_") or expected != (ds, de, bs, be):
                        valid = False
                        break
            if valid:
                yield off, off + size, f"{name}: verified static ARM overlay descriptors and linker targets"

    def __call__(self, row, data, sections, functions):
        if row["file"] == APP + "mm":
            if self.verified_elf is not data:
                self.establish_elf(data, sections)
            idx = bisect_right(self.zero_starts, row["first"]) - 1
            if idx >= 0 and row["end"] <= self.zeros[idx][1]:
                return self.zeros[idx][2]
            key = context(row, data, self.locator)
        elif row["file"] == APP + RECIPE:
            if self.checked_recipe is None:
                self.checked_recipe = recipe_valid(data)
            key = context(row, data) if self.checked_recipe else None
        else:
            key = context(row, data)
        return self.rules.pop((key, row["digest"]), None)

    def split_elf(self, row, data):
        """Split shared scanner runs at verified zero-range boundaries."""
        parts = []
        for run in row["runs"]:
            pos, stop = run["first"], run["last"] + 1
            while pos < stop:
                idx = bisect_right(self.zero_starts, pos) - 1
                reason, anchor, end = None, None, stop
                if idx >= 0 and pos + rom_scan.WIN <= self.zeros[idx][1]:
                    start, finish, reason = self.zeros[idx]
                    anchor = (start, finish)
                    end = min(stop, finish - rom_scan.WIN + 1)
                elif idx + 1 < len(self.zeros):
                    end = min(stop, self.zeros[idx + 1][0])
                piece = dict(run, first=pos, last=end - 1)
                if parts and parts[-1][:2] == (reason, anchor) and pos <= parts[-1][2][-1]["last"] + rom_scan.WIN:
                    parts[-1][2].append(piece)
                else:
                    parts.append((reason, anchor, [piece]))
                pos = end
        for reason, anchor, runs in parts:
            start, end = runs[0]["first"], runs[-1]["last"] + rom_scan.WIN
            group = dict(
                file=row["file"], first=start, end=end, runs=runs,
                positions=sum(w["last"] - w["first"] + 1 for w in runs),
                digest=rom_scan.sha(data[start:end]), begin=self.locator(start),
                finish=self.locator(end - 1), reason=reason,
            )
            if anchor:
                group["review_extent"] = list(anchor)
            if not reason:
                group["reason"] = self.rules.pop((context(group, data, self.locator), group["digest"]), None)
            yield group

    def classify(self, result, members, sections):
        reviewed = []
        for row in result["groups"]:
            data = members[row["file"]]
            if row["file"] == APP + "mm":
                reviewed.extend(self.split_elf(row, data))
            else:
                reviewed.append(dict(row, reason=self(row, data, sections, {})))
        summary = {}
        for label, rows in (
            ("total", reviewed),
            ("approved", [r for r in reviewed if r["reason"]]),
            ("unapproved", [r for r in reviewed if not r["reason"]]),
        ):
            summary[label] = {
                "positions": sum(r["positions"] for r in rows),
                "contents": len({w["sha256"] for r in rows for w in r["runs"]}),
            }
        if summary["total"] != result["summary"]["total"]:
            raise ValueError("review changed the exact scan's counts")
        return dict(result, groups=reviewed, summary=summary)
