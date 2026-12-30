set -eu
py=python3
tool="$PAL_ROOT/pal/hh/tools/mm_embed.py"
export PYTHONPATH="$PAL_ROOT/pal:$PWD/private/mm/hh/tools"
elf=private/mm/build/hh-miyoo/mm
$py -B "$tool" strip "$elf" PAL11 private/stage/pack.bin "$1" "$2" "$PAL_ROOT/pal/pal_extract_ranges.tsv" private/analysis/rc1.map
$py -B "$tool" check "$elf" "$2" private/stage/text-stage.bin
