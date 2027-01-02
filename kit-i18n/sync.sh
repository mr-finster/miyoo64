#!/usr/bin/env bash
set -euo pipefail
kit=$(cd "$(dirname "$0")" && pwd)
case ${1:-} in
  ""|--check) ;;
  *) echo "usage: $0 [--check]" >&2; exit 2 ;;
esac
status=0
for dir in \
    diddy-kong-racing/port/sdl \
    ocarina-of-time/port/kit/platform \
    paper-mario/kit/platform \
    perfect-dark/port/miyoo/kit \
    star-fox-64/port/src/port/sdl \
    super-mario-64/port/kit/platform \
    yoshis-story/hh/kit/platform; do
    for file in miyoo_common_text.h miyoo_language.h miyoo_utf8.h miyoo_glyph.inc; do
        dest="$kit/../$dir/$file"
        if ! cmp -s "$kit/$file" "$dest"; then
            if [[ ${1:-} == --check ]]; then
                echo "differs: $dir/$file"
                status=1
            else
                cp "$kit/$file" "$dest"
            fi
        fi
    done
done
exit "$status"
