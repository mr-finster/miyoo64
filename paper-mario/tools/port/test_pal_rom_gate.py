import struct
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path

import pal_rom_gate as gate
from pal_rom_gate import rom_scan as scan


class GateTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.archive = self.root / 'release.zip'
        self.rules = self.root / 'rules'
        self.word = bytes(range(32))
        self.other = bytes(range(80, 112))
        self.rules.write_text(f'.data/table+0...data/table+31\t{scan.sha(self.word)}\tfixture\n')

    def package(self, second=b'X'*32, padding=0, extra=None):
        src = f'.data\n.space {padding+1}\n.type table,@object\ntable: .incbin "data"\n.size table,64\n'
        (self.root/'data').write_bytes(self.word + second)
        subprocess.run(['cc', '-c', '-x', 'assembler', '-', '-o', 'fixture.o'],
                       cwd=self.root, input=src, text=True, check=True)
        with zipfile.ZipFile(self.archive, 'w') as z:
            z.write(self.root/'fixture.o', gate.BINARY)
            if extra is not None:
                z.writestr('extra', extra)
        found = scan.intersect(self.archive, self.word + b'!' + self.other, {})
        return scan.scan(self.archive, found, gate.reviewer(self.rules))

    def test_allowed_and_relocated(self):
        for padding in (0, 255):
            result = self.package(padding=padding)
            self.assertEqual(result['summary']['approved']['positions'], 1)
            scan.report(result, self.root/'report')

    def test_same_symbol(self):
        result = self.package(second=self.other)
        self.assertGreater(result['summary']['unapproved']['positions'], 0)
        with self.assertRaises(SystemExit):
            scan.report(result, self.root/'report')

    def test_extra_member(self):
        for word in (self.word, self.other):
            result = self.package(extra=b'!' + word)
            self.assertGreater(result['summary']['unapproved']['positions'], 0)

    def test_linker_gap_and_relocated_pointer(self):
        row = dict(file=gate.BINARY, begin='.ARM.exidx+4', finish='.init_array+0',
                   first=0, digest='unknown')
        for length, target in ((64, 4096), (176, 8192)):
            row['end'] = length+1
            sections = {'.init_array': (0, length, 4)}
            funcs = {('.text', 'frame_dummy'): target}
            prefix = bytes([1]) + bytes(length-1)
            data = prefix + struct.pack('<I', target)
            self.assertTrue(gate.reviewer()(row, data, sections, funcs))
            # The visible low byte stays unchanged. Check the full pointer.
            wrong = prefix + struct.pack('<I', target+256)
            self.assertFalse(gate.reviewer()(row, wrong, sections, funcs))
            payload = data[:16] + self.word + data[48:]
            self.assertFalse(gate.reviewer()(row, payload, sections, funcs))

    def test_bad_inputs(self):
        with self.assertRaises(FileNotFoundError):
            scan.intersect(self.archive, self.word, {})
        self.package()
        with self.assertRaises(ValueError):
            scan.intersect(self.archive, b'', {})
        with self.assertRaises(ValueError):
            scan.intersect(self.archive, self.word, {'Yay0': 1})
        self.rules.write_text('')
        with self.assertRaises(ValueError):
            gate.reviewer(self.rules)

    def test_converter_requires_exact_binary_path_and_offset(self):
        data = b'ELF fixture' + self.word
        row = dict(file=gate.CONVERTER, begin='.dynamic+197', finish='.got+1',
                   first=11, end=len(data), digest=scan.sha(self.word))
        self.rules.write_text(f'converter@11/{scan.sha(data)}\t{row["digest"]}\tfixture\n')
        check = gate.reviewer(self.rules)
        self.assertIsNone(check(dict(row, file='other'), data, {}, {}))
        self.assertIsNone(check(dict(row, first=12), data, {}, {}))
        self.assertIsNone(check(row, b'X'+data[1:], {}, {}))
        self.assertEqual(check(row, data, {}, {}), 'fixture')
        self.assertIsNone(check(row, data, {}, {}))

    def test_renderer_gap_checks_both_function_addresses(self):
        data = bytearray(struct.pack('<I64xI', 0x4034037c, 0x403395d8))
        functions = {('.text', 'cm_row_m10_rr_n_'): 0x4034037c,
                     ('.text', 'cm_row_f8_'): 0x403395d8}
        row = dict(file=gate.BINARY, begin='.rodata/sCmRowS+574',
                   finish='.rodata/sCmRowF8+0', first=2, end=69, digest='fixture')
        expected = (row['begin']+'->cm_row_f8_', scan.sha(bytes(64)))
        self.assertEqual(gate.context(row, data, {}, functions), expected)
        for pos in (0, 4, 71):
            wrong = data.copy()
            wrong[pos] ^= 1
            self.assertNotEqual(gate.context(row, wrong, {}, functions), expected)

    def test_sstage_pointer_checks_all_bytes(self):
        prefix = b'x' * 43
        data = bytearray(prefix + struct.pack('<I', 0x1000) + b'Reading the ROM\0')
        sections = {'.rodata': (0x1000, 47, 16)}
        for visible in (1, 2):
            row = dict(file=gate.BINARY, begin='dontsave/sSub+21',
                       finish=f'dontsave/sStage+{visible-1}', first=0,
                       end=43+visible, digest='unknown')
            self.assertEqual(gate.context(row, data, sections, {}),
                             ('dontsave/sSub+21->sStage', scan.sha(prefix)))
            wrong = data.copy()
            wrong[45] ^= 1
            self.assertNotEqual(gate.context(row, wrong, sections, {})[0],
                                'dontsave/sSub+21->sStage')

    def test_section_header_alignment_is_structural(self):
        for padding in range(4):
            data = bytearray(160)
            end_names = 80
            header = end_names + padding
            struct.pack_into('<I', data, 32, header)
            row = dict(file=gate.BINARY, begin='.shstrtab+8', finish='gap',
                       first=end_names-2, end=header+44, digest='fixture')
            sections = {'.shstrtab': (0, 70, 10)}
            self.assertEqual(gate.context(row, data, sections, {})[0],
                             '.shstrtab/end->section headers')
            data[header+8] = 1
            self.assertNotEqual(gate.context(row, data, sections, {})[0],
                                '.shstrtab/end->section headers')

    def test_byte_orders_and_blocks(self):
        raw = bytes(range(40))
        orders = (bytes, scan.swap16, scan.swap32, scan.shape211, scan.shape112)
        words = [fn(raw)[3:35] for fn in orders]
        with zipfile.ZipFile(self.archive, 'w') as z:
            for i, word in enumerate(words):
                z.writestr(str(i), b'!' + word)
        self.assertTrue(set(words) <= scan.intersect(self.archive, raw, {}).keys())
        for codec in ('Yay0', 'MIO0'):
            block = codec.encode() + struct.pack('>III', 40, 24, 24) + b'\xff'*8 + raw
            found = scan.intersect(self.archive, b'?' + block, {codec: 1})
            self.assertTrue(set(words) <= found.keys())
            self.assertTrue(any(found[w][0].startswith(codec) for w in words))


if __name__ == '__main__':
    unittest.main()
