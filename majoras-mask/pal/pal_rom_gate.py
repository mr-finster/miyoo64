#!/usr/bin/env python3
"""Majora's Mask PAL Rev 1 adapter for the pinned PR #71 scanner."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

import crunch64

import rom_scan

ROM_SHA1 = "bb4e4757d10727c7584c59c1f2e5f44196e9c293"
DMA_OFFSET = 0x1A8D0
DMA_COUNT = 1573
ARCHIVES = {
    17: "map_i_static",
    18: "map_grand_static",
    19: "item_name_static",
    20: "item_name_static_ger",
    21: "item_name_static_fra",
    22: "item_name_static_esp",
    23: "map_name_static",
    24: "map_name_static_ger",
    25: "map_name_static_fra",
    26: "map_name_static_esp",
    27: "icon_item_static_yar",
    28: "icon_item_24_static_yar",
    30: "schedule_dma_static_yar",
}
YAZ0_COUNT = 2447


def pal_rom(path):
    rom = path.read_bytes()
    if len(rom) != 0x2000000 or hashlib.sha1(rom).hexdigest() != ROM_SHA1:
        raise ValueError("expected canonical Majora's Mask Europe Rev 1 z64")
    return rom


def yaz0_regions(rom):
    """Use DMA extents and YAR member tables as authoritative stream bounds."""
    entries = [struct.unpack_from(">IIII", rom, DMA_OFFSET + i * 16) for i in range(DMA_COUNT)]
    if struct.unpack_from(">IIII", rom, DMA_OFFSET + DMA_COUNT * 16) != (0, 0, 0, 0):
        raise ValueError("unexpected DMA table terminator")
    regions = {}

    def add(start, end, size, source):
        if not (0 <= start < end <= len(rom)) or start in regions or rom[start:start + 4] != b"Yaz0":
            raise ValueError(f"invalid or duplicate Yaz0 extent at {start:#x}")
        declared = struct.unpack_from(">I", rom, start + 4)[0]
        if declared != size or size <= 0:
            raise ValueError(f"unexpected Yaz0 size at {start:#x}")
        regions[start] = {"end": end, "size": size, "source": source}

    for index, (vstart, vend, start, end) in enumerate(entries):
        if start != 0xFFFFFFFF and end:
            add(start, end, vend - vstart, f"DMA {index} VROM {vstart:#x}")
        if index not in ARCHIVES:
            continue
        if end or start == 0xFFFFFFFF:
            raise ValueError("expected directly stored YAR archive")
        table_size = struct.unpack_from(">I", rom, start)[0]
        if table_size % 4 or not 8 <= table_size < vend - vstart:
            raise ValueError("invalid YAR member table")
        edges = [0, *struct.unpack_from(f">{table_size // 4 - 1}I", rom, start + 4)]
        if edges[-1] > vend - vstart - table_size:
            raise ValueError("YAR member exceeds its DMA segment")
        data = start + table_size
        for member, (left, right) in enumerate(zip(edges, edges[1:])):
            if not left + 16 <= right:
                raise ValueError("invalid YAR member extent")
            offset = data + left
            size = struct.unpack_from(">I", rom, offset + 4)[0]
            add(offset, data + right, size, f"{ARCHIVES[index]} member {member}")

    markers = {match.start() for match in re.finditer(b"Yaz0", rom)}
    if markers != regions.keys() or len(regions) != YAZ0_COUNT:
        raise ValueError("Yaz0 marker coverage differs from DMA/YAR inventory")
    return regions


def decode(rom, offset, region):
    payload = bytes(crunch64.yaz0.decompress(rom[offset:region["end"]]))
    if len(payload) != region["size"]:
        raise ValueError(f"decoded size differs at {offset:#x}")
    return payload


def intersect(package, rom, regions):
    def yaz0(data, offset):
        return decode(data, offset, regions[offset])

    # The shared scanner keeps window comparison, permutations and origin ordering.
    rom_scan.DECODERS["Yaz0"] = yaz0
    try:
        return rom_scan.intersect(package, rom, {"Yaz0": sum(r["size"] >= rom_scan.WIN for r in regions.values())})
    finally:
        del rom_scan.DECODERS["Yaz0"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    parser.add_argument("rom", type=Path)
    parser.add_argument("report", type=Path)
    parser.add_argument("--inventory", type=Path)
    parser.add_argument("--policy", type=Path)
    parser.add_argument("--elf", type=Path)
    parser.add_argument("--pack", type=Path)
    parser.add_argument("--link-map", type=Path)
    args = parser.parse_args()
    if args.link_map and not args.policy:
        parser.error("--link-map requires --policy")
    if any((args.policy, args.elf, args.pack)) and not all((args.policy, args.elf, args.pack)):
        parser.error("--policy, --elf and --pack must be supplied together")
    rom = pal_rom(args.rom)
    regions = yaz0_regions(rom)
    if args.inventory:
        args.inventory.write_text(json.dumps({f"{k:#x}": v for k, v in regions.items()}, indent=2) + "\n")
    print(f"PAL ROM verified; {len(regions)} bounded Yaz0 streams", flush=True)
    found = intersect(args.zip, rom, regions)
    review = None
    if args.policy:
        from pal_rom_review import APP, Review
        review = Review(args.policy, args.elf, args.pack, args.link_map)
        members = dict(rom_scan.files(args.zip))
        if APP + "mm" not in members:
            parser.error("missing RC1 ELF")
        _, sections, _ = rom_scan.elf_locator(members[APP + "mm"])
        review.establish_elf(members[APP + "mm"], sections)
    result = rom_scan.scan(args.zip, found)
    if review:
        result = review.classify(result, members, sections)
    if review and review.rules:
        args.report.write_text(json.dumps(result, indent=2, sort_keys=True) + "\n")
        raise SystemExit(f"{len(review.rules)} stale PAL review entries")
    rom_scan.report(result, args.report)


if __name__ == "__main__":
    main()
