#!/usr/bin/env python3
"""Derive verified EU radio byte-order/relocation runs from Splat's data.

Usage: python3 tools/handheld/eu_radio_recipes.py
Requires the verified EU decompressed ROM and Splat's EU extraction. Writes
numeric metadata only to build/eu-radio; no ROM bytes are included. The
handheld build installs these recipes for the EU radio loader.
"""
import hashlib
import json
import re
import struct
from pathlib import Path

rom = Path('baserom.eu.rev0.uncompressed.z64').read_bytes()
if hashlib.sha256(rom).hexdigest() != 'df731521e7e1d3cab1e5bb9d521afa39d7152b2acd67591fff45f38ba218e11b':
    raise SystemExit('unexpected EU decompressed ROM')
symbols = Path('linker_scripts/eu/rev0/symbol_addrs_fix.txt').read_text()
main_symbols = Path('linker_scripts/eu/rev0/symbol_addrs.txt').read_text()

def symbol(text, name):
    m = re.search(r'^' + re.escape(name) + r'\s*=\s*(0x[0-9A-Fa-f]+);', text, re.M)
    if not m:
        raise ValueError(f'missing {name}')
    return int(m.group(1), 16)

out = Path('build/eu-radio')
out.mkdir(parents=True, exist_ok=True)
rx = re.compile(r'/\*\s*([0-9A-F]+)\s+([0-9A-F]+)(?:\s+([0-9A-F]+))?\s*\*/\s+\.(short|word)\s+(\S+)')
for lang in ('en', 'fr', 'de'):
    start = symbol(symbols, f'ast_radio_{lang}_ROM_START')
    end = symbol(symbols, 'ast_radio_fr_ROM_START' if lang == 'en' else f'ast_radio_{lang}_ROM_END')
    base = symbol(symbols, 'ast_radio_de_VRAM')
    table = symbol(main_symbols, f'gMsgLookup{lang.capitalize()}')
    text = Path(f'asm/eu/rev0/data/assets/ast_radio_{lang}.data.s').read_text()
    labels = set(re.findall(r'^dlabel\s+(\w+)', text, re.M))
    pos = start
    runs = []
    pointers = 0
    for line in text.splitlines():
        m = rx.fullmatch(line.strip())
        if not m:
            if re.search(r'\.(short|word|byte|ascii|space|float|double)\b', line):
                raise ValueError(f'{lang}: unsupported directive: {line}')
            continue
        off, addr = int(m[1], 16), int(m[2], 16)
        kind, operand = m[4], m[5]
        n = 2 if kind == 'short' else 4
        if off != pos or addr != base + off - start:
            raise ValueError(f'{lang}: gap or inconsistent address at {off:X}')
        pointer = not operand.startswith('0x')
        if pointer:
            expected_name = f'D_{lang}_'
            if n != 4 or not operand.startswith(expected_name) or operand not in labels:
                raise ValueError(f'{lang}: unverified pointer {operand}')
            value = int(operand[len(expected_name):], 16)
            if not base <= value < base + end - start:
                raise ValueError(f'{lang}: pointer outside bank {operand}')
            pointers += 1
        else:
            value = int(operand, 16)
        raw = rom[off:off+n]
        if len(raw) != n or int.from_bytes(raw, 'big') != value:
            raise ValueError(f'{lang}: ROM mismatch at {off:X}')
        if m[3] and int(m[3], 16) != value:
            raise ValueError(f'{lang}: Splat comment mismatch at {off:X}')
        unit = 5 if pointer else n
        if runs and runs[-1][1] == unit:
            runs[-1][0] += n
        else:
            runs.append([n, unit])
        pos += n
    if pos != end or pointers != 779 or not base <= table < base + end - start:
        raise ValueError(f'{lang}: incomplete bank, pointer count, or table')
    # Reverse the native conversion, including pointer relocation, and compare
    # every byte to the ROM. Addresses are a local proof, not shipped values.
    host_base = 0x10000000
    native = bytearray()
    pos = start
    for length, unit in runs:
        for i in range(pos, pos + length, 2 if unit == 2 else 4):
            n = 2 if unit == 2 else 4
            v = int.from_bytes(rom[i:i+n], 'big')
            if unit == 5:
                v = (v - base + host_base) & 0xffffffff
            native += v.to_bytes(n, 'little')
        pos += length
    restored = bytearray()
    pos = 0
    for length, unit in runs:
        for i in range(pos, pos + length, 2 if unit == 2 else 4):
            n = 2 if unit == 2 else 4
            v = int.from_bytes(native[i:i+n], 'little')
            if unit == 5:
                v = (v - host_base + base) & 0xffffffff
            restored += v.to_bytes(n, 'big')
        pos += length
    if restored != rom[start:end]:
        raise ValueError(f'{lang}: replay mismatch')
    result = dict(language=lang, rom_start=start, size=end-start, n64_base=base,
                  lookup_offset=table-base, pointer_count=pointers, runs=runs)
    (out / f'{lang}.json').write_text(json.dumps(result, indent=2) + '\n')
    blob = bytearray(b'SF64EUR1')
    blob += struct.pack('<IIIII', start, end-start, base, table-base, len(runs))
    blob += b''.join(struct.pack('<I', length << 3 | unit) for length, unit in runs)
    (out / f'eu_radio_{lang}.bin').write_bytes(blob)
    print(f'{lang}: {end-start} bytes, lookup +0x{table-base:X}, {pointers} verified pointers, {len(runs)} runs; ROM replay exact')
