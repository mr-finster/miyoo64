#!/bin/bash
set -euo pipefail
folder=${MM_APP_FOLDER:-MajorasMaskPALRC1}
case "$folder" in MajorasMaskPALRC1|MajorasMaskPALReview) ;; *) echo 'Unsupported isolated PAL app folder' >&2; exit 1;; esac
app="App/$folder"
dest="private/release/$app"
tpl=$PAL_ROOT/miyoo
mkdir -p "$dest/guide" private/package
cp "$PAL_ROOT"/pal/guide/*.tsv "$dest/guide/"
cp private/stage/mm_recipes.bin "$dest/"
arm-linux-gnueabihf-strip -o private/arm-stripped private/mm/build/hh-miyoo/mm
bash "$PAL_ROOT/pal/embed.sh" private/arm-stripped "$dest/mm"
chmod +x "$dest/mm"
export MM_PACKAGE_FOLDER="$folder" MM_PACKAGE_TITLE="Majora's Mask PAL" MM_PACKAGE_ICON="$tpl/icon.png"
python3 - <<'PY'
import json,os
from pathlib import Path
folder=os.environ['MM_PACKAGE_FOLDER']; title=os.environ['MM_PACKAGE_TITLE']
if folder.endswith('Review'): title += ' Review'
g={'id':'mmpal','title':title,'folder':folder,'exe':'mm','files':['mm','mm_recipes.bin']+['guide/'+p.name for p in sorted(Path('private/release/App',folder,'guide').glob('*.tsv'))],
   'icon':os.environ['MM_PACKAGE_ICON'],'env':'MM','data':'data','rom':{'name':'Majoras Mask Europe Rev 1','sha1':'bb4e4757d10727c7584c59c1f2e5f44196e9c293','size':33554432},
   'system':'MAJORASMASKPAL','minui_tag':'MMPALREVIEW' if folder.endswith('Review') else 'MMPAL'}
Path('private/package/game.json').write_text(json.dumps(g,indent=2)+'\n')
PY
name=${MM_ARCHIVE:-MajorasMaskPALRC1.zip}
case "$name" in */*|*\\*|'') echo 'Expected a local ZIP name' >&2; exit 1;; *.zip) ;; *) exit 1;; esac
python3 "$tpl/tools/miyoo_pack.py" private/package/game.json --build "$dest" -o "private/package/generated.zip" --check
python3 - "$folder" "$name" <<'PY'
import sys,zipfile
from pathlib import Path
folder,name=sys.argv[1:];app='App/'+folder+'/';out=Path('private')/name
with zipfile.ZipFile('private/package/generated.zip') as src,zipfile.ZipFile(out,'w') as dst:
 for info in src.infolist():
  data=src.read(info)
  if info.filename==app+'launch.sh':
   text=data.decode('utf-8');old='mkdir -p data\n';assert text.count(old)==1
   text=text.replace(old,'test "${PWD##*/}" = '+folder+' || exit 1\ntest ! -L data || exit 1\n'+old)
   text=text.replace('export MM_DATA=', 'export MM_PAL_DATA=')
   text=text.replace('export HOME="$DIR"', 'export HOME="$DIR"\nunset MM_PACK MM_ROM MM_CARD_ROOT MM_RECIPES')
   assert 'export MM_PAL_DATA=' in text and 'unset MM_PACK MM_ROM MM_CARD_ROOT MM_RECIPES' in text
   data=text.encode('utf-8')
  elif info.filename.endswith(('.sh','.port')) and b'APP=/mnt/SDCARD/App/' in data:
   text=data.decode('utf-8');old='mkdir -p "$APP/data"\n';assert text.count(old)==1
   text=text.replace(old,'test -d "$APP" && test ! -L "$APP" && test ! -L "$APP/data" || exit 1\n'+old)
   data=text.encode('utf-8')
  dst.writestr(info,data)
with zipfile.ZipFile(out) as z:
 assert z.testzip() is None and app+'launch.sh' in z.namelist()
 for n in z.namelist():
  if n.lower().endswith(('.z64','.n64','.v64','.sav','.srm','.state')):raise SystemExit('unexpected private file: '+n)
print('Private multi-launcher package:',out)
PY
