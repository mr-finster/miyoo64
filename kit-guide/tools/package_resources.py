#!/usr/bin/env python3
"""Create the shared, isolated Universal Guide hardware-test resource ZIP."""
import argparse
import hashlib
from pathlib import Path
import zipfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--data-repo', type=Path, required=True)
p.add_argument('--font', type=Path, required=True)
p.add_argument('--font-license', type=Path, required=True)
p.add_argument('--converter', type=Path, required=True)
p.add_argument('--out', type=Path, required=True)
a = p.parse_args()
if a.out.exists():
    p.error('refusing to overwrite an existing package')
if list(Path('/usr/local/share/ca-certificates').rglob('*.crt')):
    p.error('refusing to package host-specific CA certificates')
root = 'UniversalGuideFinalTest/'
files = {
    'fonts/DejaVuSans.ttf': (a.font.read_bytes(), 0o644),
    'fonts/DejaVu-LICENSE.txt': (a.font_license.read_bytes(), 0o644),
    'catalog/ca-bundle.crt': (Path('/etc/ssl/certs/ca-certificates.crt').read_bytes(), 0o644),
    'catalog/CA-COPYRIGHT.txt': (Path('/usr/share/doc/ca-certificates/copyright').read_bytes(), 0o644),
    'tools/PaperMarioPAL/guide-pal-rom-converter': (a.converter.read_bytes(), 0o755),
}
for src, dst in [
    ('packs/paper-mario-pal/standard', 'guides/PaperMarioPAL/standard'),
    ('packs/ocarina-of-time-pal/guide/standard', 'guides/OcarinaOfTimePAL/standard'),
]:
    source = a.data_repo / src
    for path in source.rglob('*'):
        if path.is_file() and not path.is_symlink():
            files[dst + '/' + path.relative_to(source).as_posix()] = (path.read_bytes(), 0o644)
groups = a.data_repo / 'packs/ocarina-of-time-pal/guide-groups/oot-standard.tsv'
files['guides/OcarinaOfTimePAL/standard/groups.tsv'] = (groups.read_bytes(), 0o644)
manifest = ''.join(f'{hashlib.sha256(data).hexdigest()}  {name}\n' for name, (data, _) in sorted(files.items()))
files['MANIFEST.sha256'] = (manifest.encode(), 0o644)
a.out.parent.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(a.out, 'x', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for directory in ('settings/', 'progress/', 'icons/'):
        info = zipfile.ZipInfo(root + directory, (2020, 1, 1, 0, 0, 0))
        info.external_attr = (0o40755 << 16) | 0x10
        z.writestr(info, b'')
    for name, (data, mode) in sorted(files.items()):
        info = zipfile.ZipInfo(root + name, (2020, 1, 1, 0, 0, 0))
        info.external_attr = (0o100000 | mode) << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, data)
print(a.out, hashlib.sha256(a.out.read_bytes()).hexdigest())
