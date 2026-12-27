#!/bin/bash
# run_recomp.sh <rom> <gen dir> <hle list> [N64Recomp]: the code image (romimage.py), symbols from our analysis, then
# N64Recomp; a function N64Recomp cannot translate becomes stub_<name> (the runtime's stub logs and stops if the game
# ever calls it) and the run is repeated. Writes <gen>/stubs.txt. Everything in <gen> is made from the ROM.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROM=$1; G=$2; HLE=$3; R=${4:?N64Recomp binary}
mkdir -p "$G"; : > "$G/stubs.txt"
python3 "$HERE/romimage.py" "$ROM" "$G/image.z64"
for n in $(seq 1 200); do
  python3 "$HERE/gen_syms.py" "$G/image.z64" "$G" "$HLE" "$G/stubs.txt" > "$G/gen_syms.log"
  rm -rf "$G/funcs"; mkdir -p "$G/funcs"
  out=$(cd "$G" && "$R" mp3.recomp.toml 2>&1 || true)
  bad=$(echo "$out" | sed -n 's/^Error recompiling \([A-Za-z0-9_]*\).*/\1/p' | head -1)
  if [ -z "$bad" ]; then
    echo "$out" | grep -v '^\[Info\]\|^Tail call\|^Function .* is being' | tail -3; cat "$G/gen_syms.log"; echo "stubs: $(wc -l < "$G/stubs.txt")"
    [ -s "$G/funcs/funcs.h" ] || { echo "N64Recomp wrote no funcs.h"; exit 1; }
    exit 0
  fi
  echo "$out" | grep -B2 "Error recompiling $bad" | head -2 | sed 's/^/  /'
  echo "$bad" >> "$G/stubs.txt"
done
echo "too many stubs"; exit 1
