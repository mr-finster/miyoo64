#!/usr/bin/env python3
"""Package a private guide test app from prebuilt binaries and versioned data."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[2]
GUIDE = ROOT / 'kit-guide'
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('port', choices=['paper', 'oot'])
p.add_argument('--binary', type=Path, required=True)
p.add_argument('--recipes', type=Path, required=True)
p.add_argument('--extractor', type=Path, required=True)
p.add_argument('--converter', type=Path)
p.add_argument('--converter-demo', type=Path, help='candidate converter ZIP for isolated file-catalog hardware test')
p.add_argument('--data-repo', type=Path, required=True)
p.add_argument('--out', type=Path, required=True)
p.add_argument('--resource-root', default='/mnt/SDCARD/UniversalGuideFinalTest', choices=['/mnt/SDCARD/UniversalGuideFinalTest','/mnt/SDCARD/UniversalGuideReleaseTest'])
p.add_argument('--folder', help='isolated App directory (ASCII letters and numbers)')
p.add_argument('--title', help='visible test label')
a = p.parse_args()
if a.out.exists():
    p.error('refusing to overwrite an existing package')
if a.folder and (not a.folder.isascii() or not a.folder.isalnum()):
    p.error('folder must contain only ASCII letters and numbers')
portdir = ROOT / ('paper-mario' if a.port == 'paper' else 'ocarina-of-time')
g = json.loads((portdir / 'miyoo/game-pal.json').read_text())
g.update(folder=('PaperMarioPALGuideFinalTest' if a.port == 'paper' else 'OcarinaOfTimePALGuideFinalTest'), title=('Paper Mario PAL Guide Final Test' if a.port == 'paper' else 'Ocarina of Time PAL Guide Final Test'), icon=str((portdir / 'miyoo/icon.png').resolve()))
if a.folder:
    g['folder'] = a.folder
if a.title:
    g['title'] = a.title
# The candidate packer appends the checked tool files below.
g['files'] = [g['exe'], 'recipes.bin' if a.port == 'paper' else 'oot_recipes.bin']
app = 'App/' + g['folder'] + '/'
bootstrap = '''
# Explicit test root: never touch the productive Universal Guide installation.
unset GUIDE_ONLINE_DEMO_CATALOG
export GUIDE_RESOURCE_ROOT="%s"
export GUIDE_TOOLS_DIR="$DIR/tools"
''' % a.resource_root
if a.converter_demo:
    bootstrap += '''
# Isolated test catalog and exact v0.2.0 candidate, staged under /tmp.
UG_DEMO=$(mktemp -d /tmp/ug-converter-test-XXXXXX) || exit 1
cp "$DIR/tools/converter-demo.zip" "$UG_DEMO/converter.zip" || exit 1
sed "s|UG_DEMO_PATH|$UG_DEMO|g" "$DIR/tools/converter-demo.json" > "$UG_DEMO/catalog.json" || exit 1
export GUIDE_ONLINE_DEMO_CATALOG="$UG_DEMO/catalog.json"
'''
if a.port == 'oot':
    bootstrap += 'export OOT_ASSETS="$DIR/data"\nif [ -z "${OOT_ROM:-}" ] && [ -f "$DIR/rom.z64" ]; then export OOT_ROM="$DIR/rom.z64"; fi\n'
# The port templates use DIR only after this exact cd.
with tempfile.TemporaryDirectory(prefix='guide-package-') as tmp:
    tmp = Path(tmp)
    build = tmp / 'build'
    build.mkdir()
    shutil.copyfile(a.binary, build / g['exe'])
    shutil.copyfile(a.recipes, build / g['files'][1])
    config = tmp / 'game.json'
    config.write_text(json.dumps(g))
    base_zip = tmp / 'base.zip'
    subprocess.run([sys.executable, str(portdir / 'miyoo/tools/miyoo_pack.py'), str(config), '--build', str(build), '--out', str(base_zip), '--layouts', 'app'], check=True, stdout=subprocess.DEVNULL)
    extra = {
        'tools/guide_zip_extract': (a.extractor.read_bytes(), 0o755),
    }
    for name in ('guide_online.sh', 'guide_install.sh', 'guide_port_roots.tsv', 'guide_converter_install.sh'):
        extra['tools/' + name] = ((GUIDE / 'tools' / name).read_bytes(), 0o644 if name.endswith('.tsv') else 0o755)
    if a.converter_demo:
        catalog = json.loads((a.data_repo / 'catalog.json').read_text())
        port_id = 'paper-mario-pal' if a.port == 'paper' else 'ocarina-of-time-pal'
        entries = [item for item in catalog['tools'] if item['port'] == port_id]
        if len(entries) != 1 or hashlib.sha256(a.converter_demo.read_bytes()).hexdigest() != entries[0]['sha256']:
            p.error('converter demo does not match the catalog')
        entries[0]['url'] = 'file://UG_DEMO_PATH/converter.zip'
        extra['tools/converter-demo.json'] = (json.dumps({'format_version': 1, 'packages': [], 'tools': entries}).encode(), 0o644)
        extra['tools/converter-demo.zip'] = (a.converter_demo.read_bytes(), 0o644)
    if a.port == 'oot':
        group_root = a.data_repo / 'packs/ocarina-of-time-pal/guide-groups'
        extra['tools/oot-standard-symbols.tsv'] = ((group_root / 'oot-standard-symbols.tsv').read_bytes(), 0o644)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(base_zip) as src, zipfile.ZipFile(a.out, 'x', zipfile.ZIP_DEFLATED, compresslevel=9) as dst:
        for entry in src.infolist():
            data = src.read(entry)
            if entry.filename == app + 'launch.sh':
                needle = b'cd "$DIR" || exit 1\n'
                if data.count(needle) != 1:
                    raise SystemExit('launcher template changed')
                data = data.replace(needle, needle + bootstrap.encode(), 1)
            dst.writestr(entry, data)
        for name, (data, mode) in sorted(extra.items()):
            info = zipfile.ZipInfo(app + name, (2020, 1, 1, 0, 0, 0))
            info.external_attr = (0o100000 | mode) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            dst.writestr(info, data)
print(a.out, hashlib.sha256(a.out.read_bytes()).hexdigest())
