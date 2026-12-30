#!/usr/bin/env python3
"""Negative tests for the ROM gate's context and digest boundaries."""
import os
import hashlib
from pathlib import Path
import struct
import tempfile
import unittest
from zipfile import ZipFile

import pal_rom_review as policy
import rom_scan

ROOT = Path(__file__).resolve().parent


def row(file, data, start, end):
    return {"file": policy.APP + file, "first": start, "end": end,
            "digest": hashlib.sha256(data[start:end]).hexdigest()}


class PolicyTests(unittest.TestCase):
    def setUp(self):
        self.review = policy.Review.__new__(policy.Review)
        self.review.checked_recipe = None
        self.review.rules = {}

    def add(self, match, data):
        key = policy.context(match, data)
        self.assertIsNotNone(key)
        self.review.rules[key, match["digest"]] = "test justification"

    def test_guide_initializers_require_exact_symbols_and_all_bytes(self):
        value = b"standard\0".ljust(64, b"\0") + struct.pack("<I", 1)
        self.review.symbols = {"guide_settings_package": (0x1000, 64), "hint_stage": (0x1040, 4)}
        self.review.sections = {".data": (0x1000, 0, len(value))}
        self.review.elf = value
        file_offset = lambda addr, size, allowed: addr - 0x1000
        self.assertEqual(len(self.review.guide_initializers(value, self.review.sections, file_offset)), 1)
        self.assertFalse(self.review.guide_initializers(value[:-1] + b"\1", self.review.sections, file_offset))
        self.review.symbols["hint_stage"] = (0x1044, 4)
        self.assertFalse(self.review.guide_initializers(value, self.review.sections, file_offset))

    def test_got_alignment_rejects_nonzero_or_overlapping_section(self):
        sections = {".got": (0x1000, 0, 4), ".data": (0x1028, 40, 4)}
        self.review.sections = sections
        self.review.elf = bytes(44)
        self.assertEqual(self.review.got_alignment(bytes(44), sections)[0][:2], (4, 40))
        self.assertFalse(self.review.got_alignment(bytes(10) + b"x" + bytes(33), sections))
        extra = dict(sections, intruder=(0x1010, 16, 1))
        self.assertFalse(self.review.got_alignment(bytes(44), extra))
        sections = {".data": (0x1000, 0, 4), ".game_data": (0x1028, 40, 4)}
        self.review.sections = sections
        self.assertEqual(self.review.got_alignment(bytes(44), sections)[0][:2], (4, 40))
        self.review.elf = bytes(12) + b"x" + bytes(31)
        self.assertFalse(self.review.got_alignment(bytes(44), sections))

    def test_controller_arrays_require_all_eight_exact_targets(self):
        names = ["gTitleScreen" + stem + suffix + "Tex"
                 for stem in ("ControllerNotConnectedText", "InsertControllerText")
                 for suffix in ("", "GER", "FRA", "ESP")]
        self.review.symbols = {"palController0.1": (0x1000, 16), "palController1.2": (0x1010, 16)}
        self.review.symbols.update({name: (0x6000000 + 4*i, 0) for i, name in enumerate(names)})
        value = struct.pack("<8I", *(self.review.symbols[name][0] for name in names))
        self.review.sections = {".rodata": (0x1000, 0, 32)}
        self.review.elf = value
        file_offset = lambda addr, size, allowed: addr - 0x1000
        self.assertEqual(len(self.review.controller_pointers(value, self.review.sections, file_offset)), 1)
        self.review.symbols[names[3]] = (0x6000010, 0)
        self.assertFalse(self.review.controller_pointers(value, self.review.sections, file_offset))

    def test_fr_exact_field_only(self):
        title = b"A unique example of a place name"
        def entry(key, field):
            fields = [key] + [b"x"] * 7
            fields[field] = title
            data = b"\t".join(fields) + b"\n"
            start = data.index(title)
            return data, row(policy.FR, data, start, start + len(title))
        allowed, hit = entry(b"reviewed-key", 4)
        self.add(hit, allowed)
        moved, other = entry(b"unreviewed-key", 4)
        self.assertIsNone(self.review(other, moved, {}, {}))
        moved, other = entry(b"reviewed-key", 6)
        self.assertIsNone(self.review(other, moved, {}, {}))
        changed = allowed.replace(title, b"!" + title[1:])
        self.assertIsNone(self.review(row(policy.FR, changed, hit["first"], hit["end"]), changed, {}, {}))
        self.assertEqual(self.review(hit, allowed, {}, {}), "test justification")
        self.assertIsNone(self.review(hit, allowed, {}, {}))

    def test_recipe_change_before_reviewed_range_blocks_it(self):
        with ZipFile(os.environ["MM_PAL_TEST_ZIP"]) as archive:
            recipe = archive.read("App/MajorasMaskPALRC1/mm_recipes.bin")
        self.assertTrue(policy.recipe_valid(recipe))
        hit = row(policy.RECIPE, recipe, 1000, 1032)
        self.add(hit, recipe)
        changed = recipe[:74] + bytes([recipe[74] ^ 1]) + recipe[75:]
        self.assertIsNone(self.review(hit, changed, {}, {}))
        self.review.checked_recipe = None
        self.assertIsNone(self.review(row(policy.RECIPE, recipe, 1001, 1033), recipe, {}, {}))
        self.assertEqual(self.review(hit, recipe, {}, {}), "test justification")

    def test_elf_zero_rule_stops_at_boundary(self):
        data = bytes(180)
        self.review.verified_elf = data
        self.review.zeros = [(50, 100, "verified runtime extraction destination")]
        self.review.zero_starts = [50]
        self.review.locator = lambda offset: f".data+{offset}"
        self.assertEqual(self.review(row("mm", data, 51, 83), data, {}, {}),
                         "verified runtime extraction destination")
        self.assertIsNone(self.review(row("mm", data, 69, 101), data, {}, {}))
        self.assertIsNone(self.review(row("mm", data, 0, 32), data, {}, {}))

    def test_exact_run_split_keeps_crossing_windows_unapproved(self):
        data = bytes(180)
        digest = rom_scan.sha(bytes(32))
        self.review.zeros = [(50, 100, "verified runtime extraction destination")]
        self.review.zero_starts = [50]
        self.review.locator = lambda offset: f".data+{offset}"
        group = row("mm", data, 49, 102)
        group["runs"] = [{"first": 49, "last": 70, "sha256": digest, "origin": ["raw", "bytes", 0]}]
        parts = list(self.review.split_elf(group, data))
        self.assertEqual([(g["first"], g["positions"], bool(g["reason"])) for g in parts],
                         [(49, 1, False), (50, 19, True), (69, 2, False)])
        self.assertEqual(sum(g["positions"] for g in parts), 22)

    def test_adjacent_verified_ranges_do_not_bridge_a_gap_or_overlap(self):
        merged = policy.merge_verified_ranges([(10, 30, "first"), (30, 50, "second"), (51, 70, "third")])
        self.assertEqual([(a, b) for a, b, _ in merged], [(10, 50), (51, 70)])
        self.assertIn("first", merged[0][2])
        self.assertIn("second", merged[0][2])
        with self.assertRaises(ValueError):
            policy.merge_verified_ranges([(10, 30, "first"), (29, 50, "second")])

    def test_linker_fill_requires_the_reviewed_layout(self):
        self.review.link_map = None
        self.assertEqual(self.review.adjacent_fill(bytes(32), {}, []), [])
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "other.map"
            path.write_bytes(b" *fill* 0x404ab001 0x3\n")
            self.review.link_map = path
            with self.assertRaises(ValueError):
                self.review.adjacent_fill(bytes(32), {}, [])

    def test_duplicate_policy_rule_is_an_error(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / "policy.tsv"
            line = f"example\t{rom_scan.sha(bytes(32))}\treason\n"
            path.write_text(line * 2)
            with self.assertRaises(ValueError):
                policy.load_policy(path)

    def test_overlay_table_rejects_an_unrecognized_pointer_even_with_matching_linked_bytes(self):
        size = 690 * 32
        self.review.symbols = {"gActorOverlayTable": (0x404E0000, size)}
        self.review.profiles = {0x404F0100}
        sections = {".data": (0x404E0000, 0, size)}
        self.review.sections = sections
        data = bytearray(size)
        struct.pack_into("<I", data, 0x14, 0x404F0100)
        self.review.elf = bytes(data)
        self.assertEqual(len(list(self.review.linker_tables(data, sections, lambda *_: 0))), 1)
        struct.pack_into("<I", data, 0x14, 0x404F0104)
        self.review.elf = bytes(data)
        self.assertEqual(list(self.review.linker_tables(data, sections, lambda *_: 0)), [])


if __name__ == "__main__":
    unittest.main()
