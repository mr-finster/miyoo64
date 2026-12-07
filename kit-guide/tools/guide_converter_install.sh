#!/bin/sh
# Reuse a working port converter, or use the shared online backend to install it.
set -eu
[ "$#" -ge 2 ] && [ "$#" -le 4 ] || exit 1
root=$1 ca=$2 mode=${3:-install} port=${4:-paper-mario-pal} base=${GUIDE_RESOURCE_ROOT:-}
[ -n "$base" ] && [ -d "$base" ] && [ ! -L "$base" ] || exit 1
base=$(cd "$base" && pwd -P) || exit 1
[ -d "$root" ] && [ ! -L "$root" ] || exit 1
root=$(cd "$root" && pwd -P) || exit 1
case "$mode" in check|install) ;; *) exit 1;; esac
case "$port" in
 paper-mario-pal) [ "$root" = "$base/guides/PaperMarioPAL" ] || exit 1; tool=$base/tools/PaperMarioPAL/guide-pal-rom-converter ;;
 ocarina-of-time-pal) [ "$root" = "$base/guides/OcarinaOfTimePAL" ] || exit 1; tool=$base/tools/OcarinaOfTimePAL/oot-pal-image-converter ;;
 *) exit 1;;
esac
if [ -f "$tool" ] && [ ! -L "$tool" ] && [ -x "$tool" ]; then
 if [ "$port" = paper-mario-pal ]; then "$tool" --protocol-paper-mario-pal-v1 && "$tool" --check-central-recipe; exit $?; fi
 [ "$(sha256sum "$tool" | awk '{print $1}')" = 2daa9b1988f13ea3c6b21ab9f895a05128c96f83a4ca93110bd7a1a9bc57f081 ]; exit $?
fi
[ "$mode" = install ] && [ ! -e "$tool" ] && [ ! -L "$tool" ] || exit 1
dir=$(dirname "$0")
exec sh "$dir/guide_online.sh" converter "$root" "$ca" "$port" "$dir/guide_zip_extract"
