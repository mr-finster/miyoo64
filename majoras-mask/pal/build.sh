#!/bin/bash
set -euo pipefail
export PAL_ROOT=$(realpath "$(dirname "$0")/..")
pal=$PAL_ROOT/pal
rom=$(realpath "${1:?PAL Rev 1 ROM}")
archives=$(realpath "${2:?source archive directory}")
out=${3:?new output directory}
export MIYOO_TOOLCHAIN=$(realpath "${MIYOO_TOOLCHAIN:?ARM GCC toolchain}")
export PATH="$MIYOO_TOOLCHAIN/usr/bin:$PATH" PYTHONDONTWRITEBYTECODE=1
export LC_ALL=C
mkdir "$out"
cd "$out"
mkdir -p private/{mm,stage,analysis,reference}
mm=private/mm
mm_id=bf6bd9d0d3a90fe2f8960e034fbfd328e8bdef22
xml_id=b4d0cc5d020bbb8dfc68a80801b1bedc0731dc6f
(cd "$archives"
 sha256sum -c <<'HASHES'
1131c534e62bf929b0c2a8ed33589b6b93758dcadfeaddc0a06fb74162a894f4  mm.tgz
445eb15a17b0452c086af01ccd34ab9ab142837b7275fd965df90ade18da79a0  xml.tgz
HASHES
)
tar -xzf "$archives/mm.tgz" -C "$mm" --strip-components=1 "mm-$mm_id"
tar -xzf "$archives/xml.tgz" -C private/reference --strip-components=3 --wildcards \
 "2ship2harkinian-$xml_id/mm/assets/xml/MM_PAL_11/*" \
 "2ship2harkinian-$xml_id/mm/assets/extractor/filelists/mm_pal.txt"
cp -a "$PAL_ROOT/hh" "$mm/"
cp -a "$pal/hh/." "$mm/hh/"
for patch in "$PAL_ROOT/decomp.patch" "$pal"/pal-{message,options,file-select}.patch; do
 patch --batch --fuzz=0 -d "$mm" -p1 <"$patch"
done
mkdir private/file-select-base
cp "$mm"/src/overlays/gamestates/ovl_file_choose/z_file_{choose,nameset}_NES.c private/file-select-base/
patch --batch --fuzz=0 -d "$mm" -p1 <"$pal/m2.patch"
patch --batch --fuzz=0 -d "$mm" -p1 <"$pal/pal-language.patch"
python3 "$mm/hh/tools/mm_pack.py" --pal11-text "$rom" private/reference private/stage
cmp private/stage/banks.inc "$mm/hh/src/pal_banks.inc"
(cd "$mm"
 PYTHONPATH=hh/tools python3 - "$rom" <<'PY'
from pathlib import Path
from mm_recipes import decompressed_image
import sys
sys.stdout.buffer.write(decompressed_image(Path(sys.argv[1]).read_bytes(),0x1a8d0,0x304f040)[0])
PY
) | (cd "$mm" && python3 "$pal/raw.py")
python3 "$pal/fixes.py"
python3 "$pal/localize.py"
cmp "$mm/hh/src/pal_file.h" "$pal/hh/src/pal_file.h"
(cd "$mm"
 make -C tools/ZAPD -j6
 python3 "$pal/zap.py"
 python3 "$pal/tex.py"
 touch build/hh-texbe/.stamp
 while read -r f; do
   mkdir -p "build/n64-us/$(dirname "$f")"
   python3 tools/buildtools/schc.py -o "build/n64-us/$f.inc" "$f"
 done < <(find src -name '*.schl' | sort)
 python3 "$pal/compile.py"
 python3 "$pal/audio.py"
 make -j3 -f hh/Makefile.handheld PYTHON=python3 pack
 python3 hh/tools/mm_recipes.py "$rom" ../stage/pack.bin ../stage/mm_recipes.bin --dmadata 0x1a8d0
 export EXTRA_CFLAGS="-fdebug-prefix-map=$PWD=/work/private/mm -fdebug-prefix-map=$MIYOO_TOOLCHAIN=/opt/miyoomini-toolchain"
 make -j4 -f hh/Makefile.handheld PYTHON=python3 all MM_LINK_MAP=-Wl,-Map=../analysis/rc1.map
)
bash "$pal/package.sh"
python3 "$pal/gates.py" private/MajorasMaskPAL-miyoo.zip "$rom" "$mm"
sha256sum private/MajorasMaskPAL-miyoo.zip private/release/App/MajorasMaskPAL/mm private/stage/{mm_recipes,pack}.bin >SHA256SUMS
