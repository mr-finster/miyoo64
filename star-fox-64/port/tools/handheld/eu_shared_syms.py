#!/usr/bin/env python3
"""Emit Titania cross-bank names from the verified EU banks and EU YAMLs."""
import hashlib
import re
import sys
from pathlib import Path
import yaml

rom = Path('baserom.eu.rev0.uncompressed.z64').read_bytes()
if hashlib.sha256(rom).hexdigest() != 'df731521e7e1d3cab1e5bb9d521afa39d7152b2acd67591fff45f38ba218e11b':
    raise SystemExit('eu: unexpected decompressed ROM')
segments = yaml.safe_load('segments:\n' + Path('yamls/eu/rev0/assets.yaml').read_text())['segments']
segments = {s['name']: s for s in segments if isinstance(s, dict) and 'name' in s}
symbols = {}
for name in ('ast_7_ti_2', 'ast_8_ti', 'ast_9_ti', 'ast_A_ti'):
    bank = Path(f'bin/eu/rev0/assets/{name}.bin').read_bytes()
    config = yaml.safe_load(Path(f'assets/yaml/eu/rev0/{name}.yaml').read_text())
    mapping = config[':config']['segments']
    if len(mapping) != 1:
        raise ValueError(f'{name}: unexpected segment mapping')
    seg, config_start = mapping[0]
    eu_start = segments[name]['start']
    if seg != segments[name]['vram'] >> 24 or config_start != eu_start or bank != rom[eu_start:eu_start+len(bank)]:
        raise ValueError(f'{name}: bank identity or segment mismatch')
    for entry in config.values():
        if not isinstance(entry, dict) or 'symbol' not in entry or 'offset' not in entry:
            continue
        sym, addr = entry['symbol'], entry['offset']
        if not isinstance(sym, str) or not re.fullmatch(r'[A-Za-z_]\w*', sym) or not isinstance(addr, int):
            raise ValueError(f'{name}: unsupported symbol')
        if addr >> 24 != seg or (addr & 0xffffff) >= len(bank):
            raise ValueError(f'{name}: out-of-bank symbol {sym}')
        if sym in symbols and symbols[sym] != addr:
            raise ValueError(f'{name}: conflicting {sym}')
        symbols[sym] = addr
out = Path(sys.argv[1])
out.write_text('/* EU whole-bank identity verified; declared Torch symbol offsets. */\n' + ''.join(
    f'PROVIDE({name} = 0x{addr:08X});\n' for name, addr in sorted(symbols.items())))
print(f'EU shared Titania: {len(symbols)} verified named offsets')
