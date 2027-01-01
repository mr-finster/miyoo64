"""Reviewed PAL contexts for the shared exact ROM scan."""
import argparse
import hashlib
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'tools'))
import rom_scan

BINARY = 'App/PaperMarioPAL/pm64'
CONVERTER = 'App/PaperMarioPAL/guide/tools/paper-mario-pal-image-converter'
COVER = 'Roms/PORTS/Imgs/Paper Mario PAL.png'
POLICY = Path(__file__).with_name('pal_rom_ranges.tsv')


def context(row, data, sections, functions):
    start, end = row['first'], row['end']
    digest = row['digest']
    if row['file'] == COVER:
        return f'cover@{start}/{rom_scan.sha(data)}', digest
    # The small standalone converter is deterministic. Pin the entire ELF
    # as well as each span so even a changed pointer outside a hit fails.
    if row['file'] == CONVERTER and 'begin' in row:
        return f'converter@{start}/{rom_scan.sha(data)}', digest
    if row['file'] != BINARY or 'begin' not in row:
        return None
    left, right = row['begin'], row['finish']
    if left.startswith('.rodata+') and right.startswith('.rodata+'):
        # Merged map names have no ELF symbols. Pin their offsets to the
        # first unique lookup key, excluding adjacent relocated pointers.
        _, off, size = sections['.rodata']
        key = b'tik_18_shape\0'
        origin = data.find(key, off, off+size)
        if origin >= 0 and data.count(key, off, off+size) == 1 and start >= origin-8:
            return f'.rodata/tik_18_shape{start-origin:+d}', digest
        return '.rodata/after-' + rom_scan.sha(data[start-16:start]), digest

    def word(offset):
        return struct.unpack_from('<I', data, offset)[0]

    # Validate entire pointers even if only their low bytes match. Fingerprint
    # the fixed prefix separately so relocation cannot hide new payload bytes.
    # The guide link can expose both high bytes of the previous row
    # pointer. Validate both complete functions around the 16 empty slots.
    if left == '.rodata/sCmRowS+574' and right.startswith('.rodata/sCmRowF8+'):
        if (66 < end-start <= 70
                and word(start-2) == functions.get(('.text', 'cm_row_m10_rr_n_'))
                and word(start+66) == functions.get(('.text', 'cm_row_f8_'))):
            return left+'->cm_row_f8_', rom_scan.sha(data[start+2:start+66])
    targets = {'.rodata/sCmRowS+447': 'cm_row_m10_rr_b_azd',
               '.rodata/sCmRowS+575': 'cm_row_f8_'}
    if left in targets:
        target = targets[left]
        if 65 < end-start <= 69 and word(start+65) == functions.get(('.text', target)):
            return f'{left}->{target}', rom_scan.sha(data[start:start+65])
    if left == 'dontsave/sSub+21' and right in ('dontsave/sStage+0', 'dontsave/sStage+1'):
        addr, off, size = sections['.rodata']
        visible = 1 if right.endswith('+0') else 2
        pos = word(end-visible) - addr
        if 0 <= pos <= size-16 and data[off+pos:off+pos+16] == b'Reading the ROM\0':
            return left+'->sStage', rom_scan.sha(data[start:end-visible])
    if left == '.ARM.exidx+4' and right.startswith('.init_array+'):
        pointer = sections['.init_array'][1]
        if (pointer > start+8 and pointer < end <= pointer+4
                and word(pointer) == functions.get(('.text', 'frame_dummy'))
                and not any(data[start+8:pointer])):
            return left+'->frame_dummy', rom_scan.sha(data[start:start+8])
    if left.startswith('.dynamic+') and right == '.got+1':
        addr, off, size = sections['.dynamic']
        if (start == off+size-50 and end == off+size+2
                and word(start-2) == sections['.gnu.version'][0] and word(end-2) == addr):
            return '.dynamic/end->.got', rom_scan.sha(data[start+2:end-2])
    if left == '.data/osTvType+0' and right == 'dontsave/sRect+1':
        # Alignment before dontsave varies. Pin both initializers.
        if end-start >= 32 and not any(data[start+16:end-16]):
            return left+'..'+right, rom_scan.sha(data[start:start+16]+data[end-16:end])
    if left.startswith('.shstrtab+') and right == 'gap':
        _, off, size = sections['.shstrtab']
        header = word(32)
        if (start == off+size-2 and 0 <= header-(off+size) <= 3
                and end == header+44 and not any(data[off+size:header+40])):
            return '.shstrtab/end->section headers', digest
    return f'{left}..{right}', digest


def reviewer(policy=POLICY):
    rules = {}
    for line in policy.read_text().splitlines():
        anchor, digest, reason = line.split('\t')
        if not reason.strip() or (anchor, digest) in rules or len(bytes.fromhex(digest)) != 32:
            raise ValueError('invalid PAL review entry')
        rules[anchor, digest] = reason
    if not rules:
        raise ValueError('empty PAL review')

    def check(row, data, sections, functions):
        return rules.pop(context(row, data, sections, functions), None)
    return check


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('zip', 'rom', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    rom = args.rom.read_bytes()
    if hashlib.sha1(rom).hexdigest() != '2111d39265a317414d359e35a7d971c4dfa5f9e1':
        parser.error('expected canonical Paper Mario PAL ROM')
    review = reviewer()
    found = rom_scan.intersect(args.zip, rom, {'Yay0': 2290})
    result = rom_scan.scan(args.zip, found, review)
    if BINARY not in result['members']:
        parser.error('missing PAL binary')
    rom_scan.report(result, args.output)


if __name__ == '__main__':
    main()
