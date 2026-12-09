#!/bin/sh
# Transactional prototype, restricted to an isolated test root.
set -eu
umask 077
fail() { echo "FAIL: $*" >&2; exit 1; }
[ "$#" -eq 9 ] || fail 'usage: guide_install.sh EXTRACTOR ROOT ZIP CATALOG_ID PORT FORMAT SHA256 EXPECTED_PACKAGE VERSION'
extractor=$1 root=$2 archive=$3 catalog=$4 port=$5 format=$6 hash=$7
expected=$8
version=$9
version_compare() { awk -v a="$1" -v b="$2" 'BEGIN{na=split(a,x,".");nb=split(b,y,"."); if(na>4||nb>4){print "?";exit} for(i=1;i<=4;i++){if((i<=na && (x[i]!~/^[0-9]+$/ || length(x[i])>9)) || (i<=nb && (y[i]!~/^[0-9]+$/ || length(y[i])>9))){print "?";exit} if(x[i]+0<y[i]+0){print "<";exit} if(x[i]+0>y[i]+0){print ">";exit}} print "="}'; }
[ "$(version_compare "$version" "$version")" = = ] || fail 'invalid version'
[ -d "$root" ] && [ ! -L "$root" ] || fail 'test root is missing or is a symlink'
root=$(cd "$root" && pwd -P) || fail 'test root'
case "$port" in ''|*[!a-z0-9_-]*) fail 'invalid port ID';; esac
case "$root" in
 /tmp/*) ;;
 *) roots=$(dirname "$0")/guide_port_roots.tsv
    [ -f "$roots" ] && [ ! -L "$roots" ] || fail 'missing port-root configuration'
    base=${GUIDE_RESOURCE_ROOT:-}
    [ -n "$base" ] && [ -d "$base" ] && [ ! -L "$base" ] || fail 'missing resource root'
    base=$(cd "$base" && pwd -P) || fail 'invalid resource root'
    awk -F "$(printf '\t')" -v id="$port" -v root="$root" -v base="$base" '$1==id {n++; if(base "/" $2!=root || NF!=2)bad=1} END{exit !(n==1 && !bad)}' "$roots" || fail 'invalid guide root';;
esac
lock="$root/.g314-install-lock"
mkdir "$lock" || fail 'another installation is running'
work= extract_dir= backup= target= committed=0
cleanup() {
 if [ "$committed" = 0 ] && [ -n "$backup" ] && [ -d "$backup" ] && [ ! -e "$target" ]; then
  mv "$backup" "$target" || echo "FAIL: restore manually from $backup" >&2
 fi
 [ -z "$work" ] || rm -rf -- "$work"
 [ -z "$extract_dir" ] || rm -rf -- "$extract_dir"
 rmdir "$lock" 2>/dev/null || :
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM
result=$("$extractor" "$archive" "$catalog" "$expected" "$port" "$format" "$hash") || fail 'extractor rejected package'
package_path=$(printf '%s\n' "$result" | sed -n 's/^PASS: //p')
case "$package_path" in /tmp/guide-extract-*/*) ;; *) fail 'invalid extractor output';; esac
extract_dir=${package_path%/*}; package=${package_path##*/}
case "$package" in ''|*[!a-z0-9_-]*|paper-mario-standard) fail 'invalid package ID';; esac
[ -d "$package_path" ] && [ ! -L "$package_path" ] || fail 'invalid staged package'
target="$root/$package"
[ ! -L "$target" ] || fail 'target is a symlink'
work=$(mktemp -d "$root/.g314-stage-XXXXXX") || fail 'stage creation'
mkdir "$work/package"
if [ -e "$target" ]; then
 [ -d "$target" ] || fail 'target is not a directory'
 [ -z "$(find "$target" ! -type d ! -type f -print -quit)" ] || fail 'unsafe existing package'
 [ -f "$target/.g314-online" ] || fail 'existing package has no online metadata'
 { IFS= read -r owner && IFS= read -r oldformat && IFS= read -r oldversion && IFS= read -r oldhash; } < "$target/.g314-online" || fail 'existing version is unknown'
 [ "$owner" = "$catalog" ] && [ "$oldformat" = "$format" ] || fail 'existing package is not owned by this catalog entry'
 [ "$expected" = "$package" ] && [ "$(version_compare "$oldversion" "$version")" = '<' ] || fail 'existing version is current, newer or unknown'
 cp -R "$target/." "$work/package/" || fail 'copy existing package'
fi
# Copy only verified package files. Existing private images and unknown files survive.
cp -R "$package_path/." "$work/package/" || fail 'copy new package'
if [ -d "$target/images" ]; then
 # Preserve all previously generated or user images. The new map remains authoritative.
 if [ -f "$package_path/images/map.tsv" ]; then cp "$package_path/images/map.tsv" "$work/map.tsv" || fail 'stage map'; fi
 cp -R "$target/images/." "$work/package/images/" || fail 'preserve existing images'
 if [ -f "$work/map.tsv" ]; then cp "$work/map.tsv" "$work/package/images/map.tsv" || fail 'restore new map';
 else rm -f -- "$work/package/images/map.tsv"; fi
fi
printf '%s\n%s\n%s\n%s\n' "$catalog" "$format" "$version" "$hash" > "$work/package/.g314-online" || fail 'metadata'
if [ -e "$target" ]; then
 backup=$(mktemp -d "$root/.g314-backup-XXXXXX") || fail 'backup creation'
 rmdir "$backup" || fail 'backup preparation'
 mv "$target" "$backup" || fail 'backup move'
fi
mv "$work/package" "$target" || fail 'publish'
committed=1
printf 'PASS: %s\n' "$target"
[ -z "$backup" ] || printf 'BACKUP: %s\n' "$backup"
