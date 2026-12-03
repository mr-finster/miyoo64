#!/bin/bash
# run_recomp.sh <rom> <gen dir> <hle list> [N64Recomp]: symbols from our analysis, then N64Recomp; a function N64Recomp
# cannot analyse is renamed stub_<addr> (ignored: the runtime's stub logs and stops if the game ever calls it) and the
# run repeated. Writes <gen>/stubs.txt.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROM=$1; G=$2; HLE=$3; R=${4:?N64Recomp binary}
mkdir -p "$G"; cp "$HLE" "$G/names.txt"; : > "$G/stubs.txt"
for n in $(seq 1 200); do
  python3 "$HERE/gen_syms.py" "$ROM" "$G" "$G/names.txt" > /dev/null
  rm -rf "$G/funcs"; mkdir -p "$G/funcs"
  out=$(cd "$G" && "$R" drm.recomp.toml 2>&1 || true)
  bad=$(echo "$out" | sed -n 's/^Error recompiling \(func_[0-9A-F]*\).*/\1/p' | head -1)
  if [ -z "$bad" ]; then echo "$out" | grep -v '^\[Info\]' | tail -3; echo "stubs: $(wc -l < "$G/stubs.txt")"; exit 0; fi
  a=${bad#func_}
  echo "$out" | grep -B2 "Error recompiling $bad" | head -2 | sed 's/^/  /'
  echo "stub_$a $a" >> "$G/names.txt"; echo "$a" >> "$G/stubs.txt"
done
echo "too many stubs"; exit 1
