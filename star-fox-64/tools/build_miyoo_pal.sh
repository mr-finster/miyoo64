#!/usr/bin/env bash
# Package the EU handheld build only after the same zero-budget ROM scan used
# by the US port, plus a scan of every entry in the finished ZIP.
set -euo pipefail
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
PORT=$ROOT/port
cd "$ROOT"
B=${BUILD_DIR:-build/miyoo-pal}
BANK=${BANK_DIR:-build/banks-miyoo-pal}
OUT_DIR=${OUT_DIR:-$PORT/build/release-pal}
OUT=$OUT_DIR/StarFox64PAL-miyoo.zip
TC="${MIYOO_TOOLCHAIN:-/opt/miyoomini-toolchain}/usr/bin/arm-linux-gnueabihf-"
ROM=$PORT/baserom.eu.rev0.z64
GAME=miyoo/game-pal.json
DEFINES='F3DEX_GBI=1 _LANGUAGE_C=1 VERSION_EU=1 NON_MATCHING=1 AVOID_UB=1 NDEBUG=1 _MIPS_SZLONG=32 PORT_PROFILE=1 TARGET_HANDHELD=1 HANDHELD=1 TARGET_MIYOO=1 MIYOO=1'
ARGS=(-f Makefile.handheld PLAT=miyoo "BUILD_DIR=$B" "BANK_DIR=$BANK" N64_ELF=build/starfox64.eu.rev0.elf N64_LD=linker_scripts/eu/rev0/starfox64.ld BASEROM_U=baserom.eu.rev0.uncompressed.z64 "DEFINES=$DEFINES")
test -x "${TC}strip" && test -f "$ROM" && test -f "$PORT/$B/sf64"
test "$(sha1sum "$ROM" | cut -d' ' -f1)" = 05b307b8804f992af1a1e2fbafbd588501fdf799
(cd "$PORT" && make "${ARGS[@]}" -q all) || { echo 'FAIL: PAL build is missing or out of date' >&2; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/stage" "$TMP/unpacked"
# Every compiled game and port source must be in the repository; generated
# ROM-derived bank C files are intentionally outside print-code-sources.
list=$(cd "$PORT" && make "${ARGS[@]}" -s print-code-sources)
n=0
for f in $list; do
  n=$((n+1))
  git ls-files --error-unmatch "port/$f" >/dev/null 2>&1 || { echo "FAIL: untracked compiled source $f" >&2; exit 1; }
done
test "$n" -ge 100
"${TC}readelf" -SW "$PORT/$B/sf64" | grep -Eq ' \.hhasset +NOBITS ' || { echo 'FAIL: asset section is not NOBITS' >&2; exit 1; }
# EU has no linked US radio bank; all three EU banks are reconstructed.
"${TC}readelf" -SW "$PORT/$B/sf64" | grep -Eq ' \.ast_radio +PROGBITS +[0-9a-f]+ +[0-9a-f]+ +000000 ' || { echo 'FAIL: unexpected linked radio section' >&2; exit 1; }
sym() { "${TC}nm" "$PORT/$B/sf64" | awk -v s="$1" '$3 == s && !f { print $1; f = 1 }'; }
DS=$(sym __data_start); AS=$(sym __assets_start); HS=$(sym __start_dontsave); HE=$(sym __stop_dontsave)
test -n "$DS" && test -n "$AS" && test -n "$HS" && test -n "$HE"
COPIES=$("${TC}readelf" -rW "$PORT/$B/sf64" | awk '$3 == "R_ARM_COPY" { print $1, $5 }')
BAD=$(echo "$COPIES" | while read -r a name; do
  [ -n "$a" ] || continue
  v=$((0x$a))
  if [ "$v" -ge "$((0x$DS))" ] && [ "$v" -lt "$((0x$AS))" ] &&
     ! { [ "$v" -ge "$((0x$HS))" ] && [ "$v" -lt "$((0x$HE))" ]; }; then
    case "${name%%@*}" in stdin|stdout|stderr) ;; *) echo "$name at 0x$a";; esac
  fi
done)
test -z "$BAD" || { echo "FAIL: libc variables inside the save-state range: $BAD" >&2; exit 1; }
# Same history policy as the US release gate; upstream PRs merged as sent.
MERGED_AS_SENT='e44336a05b776693f9552f6fd0ad1c0d7669e576
8f203dbc2ea2c0ced311169e5ee5feb177e6954e
f8ba3af8a467cb2ce64524c01fb5361f9e1f4bdd
6cd169f0783403533e751ec7df2396ee997fd4ff
f760241c258edfcbce182a375e67dafefa385d31
115a7a49a21a4371ab5f03a2cedcfacbf7737c3c
8972942dbc69a10ae2ae44f306a00ad7e359741b'
if git rev-list HEAD | grep -vxF "$MERGED_AS_SENT" | git log --stdin --no-walk --format=%B | grep -i -E 'co-authored-by|generated with'; then
  echo 'FAIL: attribution in commit history' >&2; exit 1
fi
test "$(awk '/^BANKS :=/{print NF-2}' "$PORT/$B/gen/banks.mk")" -eq 57 || { echo 'FAIL: expected 57 EU banks' >&2; exit 1; }
(cd "$PORT" && python3 tools/handheld/derive_recipes.py baserom.eu.rev0.uncompressed.z64 build/starfox64.eu.rev0.elf "$BANK" "$B/gen/banks.mk" "$TMP/recipes.bin")
cmp "$TMP/recipes.bin" "$PORT/$B/recipes.bin"
cp "$PORT/$B/"{sf64,recipes.bin,embedded.bin,eu_radio_en.bin,eu_radio_fr.bin,eu_radio_de.bin} "$TMP/stage/"
"${TC}strip" --strip-unneeded -R .comment "$TMP/stage/sf64"
chmod +x "$TMP/stage/sf64"
awk '{ sub(/^\.(data|rodata)(\.rel(\.ro)?(\.local)?)?\./, "", $2); print "00000000 D " $2 }' "$PORT/$B/gen/hhasset.txt" > "$TMP/asset-syms"
python3 tools/leak_scan.py --rom "$ROM" --image "$PORT/$B/sf64.rom" --asset-syms "$PORT/$B/gen/asset_syms.ld,$TMP/asset-syms" --budget-kb 0 "$PORT/$B/sf64" "$TMP/stage/"* miyoo/templates/* "$GAME" miyoo/icon.png
python3 miyoo/tools/miyoo_pack.py "$GAME" --build "$TMP/stage" -o "$TMP/pal.zip" --check
python3 - "$TMP/pal.zip" "$TMP/unpacked" <<'PY'
import sys, zipfile
from pathlib import Path
z=zipfile.ZipFile(sys.argv[1]); assert z.testzip() is None
app='App/LylatWarsPAL/'
want={'sf64','recipes.bin','embedded.bin','eu_radio_en.bin','eu_radio_fr.bin','eu_radio_de.bin','launch.sh','config.json','icon.png','full_resolution'}
assert {n[len(app):] for n in z.namelist() if n.startswith(app)} == want
for n in z.namelist():
 p=Path(n)
 if p.is_absolute() or '..' in p.parts or n.lower().endswith(('.z64','.n64','.v64','.sav','.eeprom')):
  raise SystemExit('FAIL: unexpected path or private data: '+n)
 if not n.endswith('/'):
  d=z.read(n)
  if d[:4] in (b'\x80\x37\x12\x40',b'\x37\x80\x40\x12',b'\x40\x12\x37\x80'):
   raise SystemExit('FAIL: ROM header in '+n)
  if any(s in d for s in (b'xmpmeta',b'Photoshop',b'/home/',b'/Users/',b'/root/')):
   raise SystemExit('FAIL: host path or authoring metadata in '+n)
z.extractall(sys.argv[2])
PY
find "$TMP/unpacked" -type f -print0 | xargs -0 python3 tools/leak_scan.py --rom "$ROM" --image "$PORT/$B/sf64.rom" --asset-syms "$PORT/$B/gen/asset_syms.ld,$TMP/asset-syms" --budget-kb 0
mkdir -p "$OUT_DIR"
cp "$TMP/pal.zip" "$OUT"
sha256sum "$OUT"
