#!/usr/bin/env python3
"""Exact ZIP/ROM window intersection, including unaligned and zero windows."""
import argparse
import hashlib
import json
import re
import struct
import zipfile
from pathlib import Path

WIN = 32


# Existing Paper Mario decoders and M1 byte permutations.
def mio0_decode(d, off):
    if d[off:off+4] != b'MIO0': return None
    size, coff, uoff = struct.unpack('>III', d[off+4:off+16])
    if size > 4 << 20: return None
    out = bytearray(); layout = off + 16; cp = off + coff; up = off + uoff
    bits = 0; nbits = 0
    try:
        while len(out) < size:
            if nbits == 0:
                bits = struct.unpack('>I', d[layout:layout+4])[0]; layout += 4; nbits = 32
            if bits & 0x80000000:
                out.append(d[up]); up += 1
            else:
                b0, b1 = d[cp], d[cp+1]; cp += 2
                length = (b0 >> 4) + 3; dist = ((b0 & 0xF) << 8 | b1) + 1
                for _ in range(length): out.append(out[-dist])
            bits = (bits << 1) & 0xffffffff; nbits -= 1
    except (IndexError, struct.error):
        return None
    return bytes(out[:size])

def yay0_decode(d, off):
    if d[off:off+4] != b'Yay0': return None
    size, loff, coff = struct.unpack('>III', d[off+4:off+16])
    if size > 4 << 20 or size == 0: return None
    out = bytearray(); mp = off + 16; lp = off + loff; cp = off + coff
    bits = 0; nbits = 0
    try:
        while len(out) < size:
            if nbits == 0:
                bits = struct.unpack('>I', d[mp:mp+4])[0]; mp += 4; nbits = 32
            if bits & 0x80000000:
                out.append(d[cp]); cp += 1
            else:
                link = d[lp] << 8 | d[lp+1]; lp += 2
                dist = (link & 0xFFF) + 1; n = link >> 12
                if n == 0: n = d[cp] + 18; cp += 1
                else: n += 2
                if dist > len(out): return None
                for _ in range(n): out.append(out[-dist])
            bits = (bits << 1) & 0xffffffff; nbits -= 1
    except (IndexError, struct.error):
        return None
    return bytes(out[:size])

def swap16(b):
    a = bytearray(b); n = len(b) // 2 * 2
    a[0:n:2], a[1:n:2] = b[1:n:2], b[0:n:2]; return bytes(a)
def swap32(b):
    a = bytearray(b); n = len(b) // 4 * 4
    a[0:n:4], a[1:n:4], a[2:n:4], a[3:n:4] = b[3:n:4], b[2:n:4], b[1:n:4], b[0:n:4]; return bytes(a)
def shape211(b):  # per word: 2-byte field then two bytes
    a = bytearray(b); n = len(b) // 4 * 4
    a[0:n:4], a[1:n:4] = b[1:n:4], b[0:n:4]; return bytes(a)
def shape112(b):
    a = bytearray(b); n = len(b) // 4 * 4
    a[2:n:4], a[3:n:4] = b[3:n:4], b[2:n:4]; return bytes(a)


DECODERS = {'Yay0': yay0_decode, 'MIO0': mio0_decode}


def files(path):
    with zipfile.ZipFile(path) as archive:
        names = archive.namelist()
        if not names or len(set(names)) != len(names):
            raise ValueError('empty archive or duplicate names')
        for name in sorted(names):
            yield name, archive.read(name)


def intersect(path, rom, expected):
    if len(rom) < WIN:
        raise ValueError('short ROM')
    wanted = set()
    for _, data in files(path):
        wanted.update(data[i:i+WIN] for i in range(len(data)-WIN+1))
    if not wanted:
        raise ValueError('no scannable files')
    found = {}

    def visit(data, source):
        for transform in (bytes, swap16, swap32, shape211, shape112):
            view = transform(data)
            hits = wanted.intersection(view[i:i+WIN] for i in range(len(view)-WIN+1))
            for word in hits:
                found.setdefault(word, [source, transform.__name__, view.index(word)])
            wanted.difference_update(hits)

    visit(rom, 'raw')
    for codec, count in sorted(expected.items()):
        decoded = 0
        for match in re.finditer(codec.encode(), rom):
            block = DECODERS[codec](rom, match.start())
            if block and len(block) >= WIN:
                visit(block, f'{codec}@{match.start():x}')
                decoded += 1
        if decoded != count:
            raise ValueError(f'{codec}: expected {count} blocks, decoded {decoded}')
    return found

def sha(data):
    return hashlib.sha256(data).hexdigest()


def elf_locator(data):
    """Resolve file offsets using section indices, excluding non-file-backed symbols."""
    import bisect
    import subprocess
    import tempfile

    with tempfile.NamedTemporaryFile() as tmp:
        tmp.write(data)
        tmp.flush()
        lines = subprocess.check_output(
            ['readelf', '-SWs', tmp.name], text=True, errors='replace'
        ).splitlines()
    sections = {}
    symbols = {}
    functions = {}
    for line in lines:
        match = re.match(r'\s*\[\s*(\d+)\]\s+(\S+)\s+(\S+)\s+(\w+)\s+(\w+)\s+(\w+)\s', line)
        if match:
            idx, name, kind, addr, off, size = match.groups()
            if kind != 'NOBITS' and idx != '0':
                sections[idx] = name, int(addr, 16), int(off, 16), int(size, 16)
        fields = line.split()
        if len(fields) >= 8 and fields[3] in ('FUNC', 'OBJECT') and fields[6] in sections:
            name, addr, off, size = sections[fields[6]]
            start = int(fields[1], 16) - addr
            if fields[3] == 'FUNC' and 0 <= start < size:
                functions[name, fields[7]] = addr + start
            if 0 <= start < size and int(fields[2], 0):
                symbols[off + start] = (fields[7], int(fields[2], 0))
    if not sections:
        raise ValueError('missing ELF sections')
    starts = sorted(symbols)

    def locate(pos):
        for name, _, off, size in sections.values():
            if off <= pos < off + size:
                n = bisect.bisect_right(starts, pos)
                if n and starts[n-1] >= off:
                    start = starts[n-1]
                    symbol, length = symbols[start]
                    if pos < start + length:
                        return f'{name}/{symbol}+{pos-start}'
                return f'{name}+{pos-off}'
        return 'gap'
    return locate, {name: (addr, off, size) for name, addr, off, size in sections.values()}, functions


def groups(data, found):
    """Connected runs of matching windows, compressing repeated positions."""
    runs = []
    for pos in range(len(data)-WIN+1):
        word = data[pos:pos+WIN]
        if word not in found:
            continue
        if runs and pos > runs[-1]['last'] + WIN:
            yield runs
            runs = []
        if runs and pos == runs[-1]['last'] + 1 and word == previous:
            runs[-1]['last'] = pos
        else:
            runs.append(dict(first=pos, last=pos, sha256=sha(word), origin=found[word]))
        previous = word
    if runs:
        yield runs


def scan(path, found, review=None):
    rows = []
    members = []
    for name, data in files(path):
        members.append(name)
        locate, sections, functions = (elf_locator(data) if data.startswith(b'\x7fELF')
                                       else (None, {}, {}))
        for runs in groups(data, found):
            start, end = runs[0]['first'], runs[-1]['last'] + WIN
            row = dict(file=name, first=start, end=end, runs=runs,
                       positions=sum(r['last']-r['first']+1 for r in runs),
                       digest=sha(data[start:end]))
            if locate:
                row.update(begin=locate(start), finish=locate(end-1))
            row['reason'] = review(row, data, sections, functions) if review else None
            rows.append(row)
    summary = {}
    for label, subset in [('total', rows), ('approved', [r for r in rows if r['reason']]),
                          ('unapproved', [r for r in rows if not r['reason']])]:
        summary[label] = dict(positions=sum(r['positions'] for r in subset),
                              contents=len({w['sha256'] for r in subset for w in r['runs']}))
    return dict(members=members, summary=summary, groups=rows)


def report(result, output):
    output.write_text(json.dumps(result, indent=2, sort_keys=True) + '\n')
    for row in result['groups']:
        print(row['file'], hex(row['first']), row.get('begin', ''), row['positions'],
              row['reason'] or 'UNAPPROVED')
    print(result['summary'])
    if result['summary']['unapproved']['positions']:
        raise SystemExit(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('zip', type=Path)
    parser.add_argument('rom', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--sha256', required=True)
    for codec in DECODERS:
        parser.add_argument('--'+codec, type=int, help='expected decoded blocks >=32 bytes')
    args = parser.parse_args()
    rom = args.rom.read_bytes()
    if sha(rom) != args.sha256:
        parser.error('ROM checksum mismatch')
    expected = {k: v for k, v in vars(args).items() if k in DECODERS and v is not None}
    report(scan(args.zip, intersect(args.zip, rom, expected)), args.output)


if __name__ == '__main__':
    main()
