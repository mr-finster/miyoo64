#!/bin/bash
set -euo pipefail
app=App/MajorasMaskPALRC1
dest=private/release/$app
tpl=$PAL_ROOT/miyoo
mkdir -p "$dest/data" "$dest/guide"
cp "$PAL_ROOT"/pal/guide/*.tsv "$dest/guide/"
PYTHONPATH="$tpl/tools" python3 -c "from miyoo_pack import icon_64; import sys; open(sys.argv[2],'wb').write(icon_64(open(sys.argv[1],'rb').read()))" "$tpl/icon.png" "$dest/icon.png"
sed -e 's/@TITLE@/MM PAL RC1/g;s/@ROMNAME@/Majoras Mask Europe Rev 1/g' "$tpl/templates/app_config.json" > "$dest/config.json"
sed -e 's/@TITLE@/Majoras Mask PAL/g;s/@FOLDER@/MajorasMaskPALRC1/g;s/@ENV@_DATA/MM_PAL_DATA/g;s|@DATADIR@|$DIR/data|g;s/@ENV@/MM/g;s/@EXE@/mm/g' -e '/^export HOME=/a unset MM_PACK MM_ROM MM_CARD_ROOT MM_RECIPES' "$tpl/templates/launch.sh" > "$dest/launch.sh"
sed -i '/^mkdir -p data/i test "${PWD##*/}" = MajorasMaskPALRC1 || exit 1\ntest ! -L data || exit 1' "$dest/launch.sh"
chmod +x "$dest/launch.sh"
touch "$dest/full_resolution"
cp private/stage/mm_recipes.bin "$dest/"
arm-linux-gnueabihf-strip -o private/arm-stripped private/mm/build/hh-miyoo/mm
bash "$PAL_ROOT/pal/embed.sh" private/arm-stripped "$dest/mm"
chmod +x "$dest/mm"
sh -n "$dest/launch.sh"
cd private/release
python3 - <<'PY'
import os
from zipfile import ZipFile,ZIP_DEFLATED,ZipInfo
from pathlib import Path
p=Path('App/MajorasMaskPALRC1')
name = os.environ.get('MM_ARCHIVE', 'MajorasMaskPALRC1.zip')
if Path(name).name != name or not name.endswith('.zip'):
 raise ValueError('expected a local ZIP name')
output = Path('..') / name
temporary = output.with_suffix('.zip.tmp')
with ZipFile(temporary,'w',ZIP_DEFLATED) as z:
 z.mkdir(str(p/'data')+'/')
 for f in ('config.json','full_resolution','icon.png','launch.sh','mm','mm_recipes.bin', *sorted('guide/'+x.name for x in (p/'guide').glob('*.tsv'))):
  src=p/f
  info=ZipInfo(str(src))
  info.external_attr=src.stat().st_mode<<16
  z.writestr(info,src.read_bytes(),compress_type=ZIP_DEFLATED)
temporary.replace(output)
PY
