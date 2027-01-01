#!/bin/bash
# run_recomp.sh <rom> <gen dir> <hle list> [N64Recomp]: symbols from our analysis, then N64Recomp; a function N64Recomp
# cannot translate becomes stub_<name> (the runtime's stub logs and stops if the game ever calls it) and the run is
# repeated for USA. PAL stops on any new failure. Writes <gen>/stubs.txt.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROM=$1; G=$2; HLE=$3; R=${4:?N64Recomp binary}
mkdir -p "$G"
if [ -e "$G/rom.z64" ]; then
  cmp -s "$ROM" "$G/rom.z64" || { echo "Different ROM in $G. Use a fresh directory." >&2; exit 1; }
else
  cp "$ROM" "$G/rom.z64"
fi
case "${HLE##*/}" in
  ys_pal_hle.txt) cp "$HERE/pal_stubs.txt" "$G/stubs.txt" ;;
  *) cp "$HERE/known_stubs.txt" "$G/stubs.txt" ;;
esac # what N64Recomp could not translate last time (libultra exception, TLB and COP0 code)
for n in $(seq 1 200); do
  python3 "$HERE/gen_syms.py" "$G/rom.z64" "$G" "$HLE" "$G/stubs.txt" > "$G/gen_syms.log"
  rm -rf "$G/funcs"; mkdir -p "$G/funcs"
  status=0
  out=$(cd "$G" && "$R" ys.recomp.toml 2>&1) || status=$?
  bad=$(echo "$out" | sed -n 's/^Error recompiling \([A-Za-z0-9_]*\).*/\1/p' | head -1)
  if [ -z "$bad" ]; then
    echo "$out" | grep -v '^\[Info\]\|^Tail call\|^Function .* is being' | tail -3; cat "$G/gen_syms.log"; echo "stubs: $(wc -l < "$G/stubs.txt")"
    [ "$status" = 0 ] && [ -s "$G/funcs/funcs.h" ] || { echo "N64Recomp wrote no funcs.h"; exit 1; }
    sed -i 's/^\( *\)0 = \(MEM_[A-Z]*(\)/\1(void) \2/' "$G"/funcs/*.c # lw $zero (func_80071FF0): a read for nothing
    python3 "$HERE/spcheck.py" "$G" "${HLE##*/}" || { echo "functions cut at a wrong place (above)"; exit 1; }
    exit 0
  fi
  echo "$out" | grep -B2 "Error recompiling $bad" | head -2 | sed 's/^/  /'
  if [ "${HLE##*/}" = ys_pal_hle.txt ]; then
    echo "Unexpected PAL translation failure: $bad" >&2
    exit 1
  fi
  echo "$bad" >> "$G/stubs.txt"
done
echo "too many stubs"; exit 1
