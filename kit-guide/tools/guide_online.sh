#!/bin/sh
# Backend for the in-game guide selector. Writes only to an isolated test root.
set -eu
umask 077
PATH="/mnt/SDCARD/.tmp_update/bin:$PATH"; export PATH
unset GH_TOKEN GITHUB_TOKEN GITHUB_AUTH_TOKEN GH_ENTERPRISE_TOKEN CURL_CA_BUNDLE SSL_CERT_FILE SSL_CERT_DIR CURL_HOME
unset http_proxy https_proxy HTTP_PROXY HTTPS_PROXY ALL_PROXY all_proxy NO_PROXY no_proxy
fail(){ echo "FAIL: $*" >&2; exit 1; }
[ "$#" -ge 4 ] || fail 'usage: guide_online.sh list ROOT CA | install ROOT CA ID EXTRACTOR INSTALLER'
action=$1 root=$2 ca=$3
case "$action" in list) port=$4;; converter) [ "$#" = 5 ] || fail 'converter arguments'; port=$4;; install) [ "$#" = 7 ] || fail 'install arguments'; port=$7;; *) fail 'unknown action';; esac
case "$port" in ''|*[!a-z0-9_-]*) fail 'invalid port ID';; esac
# Initialize only a configured guide root within the selected resource base.
if [ ! -e "$root" ] && [ ! -L "$root" ]; then
 base=${GUIDE_RESOURCE_ROOT:-}; roots=$(dirname "$0")/guide_port_roots.tsv
 [ -n "$base" ] && [ -d "$base" ] && [ ! -L "$base" ] && [ -f "$roots" ] && [ ! -L "$roots" ] || fail 'missing resource configuration'
 base=$(cd "$base" && pwd -P) || fail 'invalid resource root'
 rel=$(awk -F "$(printf '\t')" -v id="$port" '$1==id && NF==2 {n++; value=$2} END{if(n==1) print value; else exit 1}' "$roots") || fail 'invalid port root'
 case "$rel" in guides/[A-Za-z0-9_-]*) ;; *) fail 'invalid configured guide path';; esac
 case "${rel#guides/}" in *[!A-Za-z0-9_-]*|'') fail 'invalid configured guide path';; esac
 [ "$root" = "$base/$rel" ] || fail 'invalid guide root'
 [ ! -L "$base/guides" ] || fail 'unsafe guides directory'
 mkdir -p "$base/guides" || fail 'guides directory'
 [ -d "$base/guides" ] && [ ! -L "$base/guides" ] || fail 'unsafe guides directory'
 mkdir "$root" 2>/dev/null || [ -d "$root" ] || fail 'guide root creation'
 for dir in settings progress; do
  [ ! -L "$base/$dir" ] || fail 'unsafe state directory'
  mkdir -p "$base/$dir" || fail 'state directory creation'
  [ -d "$base/$dir" ] && [ ! -L "$base/$dir" ] || fail 'unsafe state directory'
 done
fi
[ -d "$root" ] && [ ! -L "$root" ] || fail 'missing test root'
root=$(cd "$root" && pwd -P) || fail 'invalid test root'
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
for cmd in jq curl sha256sum wc mktemp awk; do command -v "$cmd" >/dev/null 2>&1 || fail "missing $cmd"; done
work=$(mktemp -d /tmp/guide-online-XXXXXX) || fail 'temporary directory'
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
catalog_url='https://raw.githubusercontent.com/SunnyBoon/universal-guide-miyoo64/main/catalog.json'
demo=${GUIDE_ONLINE_DEMO_CATALOG:-}
if [ -n "$demo" ]; then
 case "$root" in /tmp/*|/mnt/SDCARD/UniversalGuideFinalTest/guides/PaperMarioPAL|/mnt/SDCARD/UniversalGuideFinalTest/guides/OcarinaOfTimePAL) ;; *) fail 'demo requires isolated test root';; esac
 demo=$(readlink -f "$demo") || fail 'demo catalog'
 case "$demo" in /tmp/*) ;; *) fail 'demo catalog outside /tmp';; esac
 [ -f "$demo" ] && cp "$demo" "$work/catalog" || fail 'demo catalog'
else
 [ -f "$ca" ] && [ -s "$ca" ] || fail 'missing CA bundle'
 (ulimit -f 512; curl --disable --fail --silent --show-error --location --proto '=https' --proto-redir '=https' --max-redirs 5 --connect-timeout 15 --max-time 60 --max-filesize 262144 --cacert "$ca" --output "$work/catalog" "$catalog_url") || fail 'catalog download'
fi
size=$(wc -c < "$work/catalog"); [ "$size" -gt 0 ] && [ "$size" -le 262144 ] || fail 'catalog size'
if [ "$action" = converter ]; then
 base=${GUIDE_RESOURCE_ROOT:-}
 [ -n "$base" ] && [ -d "$base" ] && [ ! -L "$base" ] || fail 'missing resource root'
 base=$(cd "$base" && pwd -P) || fail 'invalid resource root'
 case "$port" in paper-mario-pal) expected="$base/guides/PaperMarioPAL";; ocarina-of-time-pal) expected="$base/guides/OcarinaOfTimePAL";; *) fail 'invalid port';; esac
 [ "$root" = "$expected" ] || fail 'invalid guide root'
 extractor=$5
 case "$port" in
  paper-mario-pal) id=paper-mario-pal-converter; protocol=paper-mario-pal-v1; rel=tools/PaperMarioPAL/guide-pal-rom-converter; recipe=813c55f8d96dbfd1af0d69f7f0f7e933126bbe12f344bca834cd1464b90e7715 ;;
  ocarina-of-time-pal) id=ocarina-of-time-pal-converter; protocol=oot-pal-rom-output-v1; rel=tools/OcarinaOfTimePAL/oot-pal-image-converter; recipe='' ;;
  *) fail 'unsupported converter port' ;;
 esac
 jq -r --arg id "$id" --arg port "$port" --arg protocol "$protocol" --arg recipe "$recipe" '
  if .format_version != 1 or (.tools|type)!="array" then error("catalog format") else . end |
  [.tools[] | select(.id==$id and .port==$port and .availability=="available" and .protocol==$protocol and .compatible_package_format==1)] |
  if length!=1 then error("converter selection") else .[0] end |
  if ((.url|type)=="string" and (.url|test("^(https://[^/@[:space:]]+/[^[:space:]]*|file:///tmp/[^[:space:]]+)$")) and
      (.size|type)=="number" and .size>0 and .size<=4194304 and (.size|floor)==.size and
      (.sha256|type)=="string" and (.sha256|test("^[0-9a-f]{64}$")) and
      (.binary_sha256|type)=="string" and (.binary_sha256|test("^[0-9a-f]{64}$")) and
      ($recipe=="" or .recipe_sha256==$recipe)) then [.url,(.size|tostring),.sha256,.binary_sha256]|@tsv else error("converter metadata") end' "$work/catalog" > "$work/converter" || fail 'converter catalog'
 IFS="$(printf '\t')" read -r url bytes hash binary_hash < "$work/converter" || fail 'converter metadata'
 case "$url" in
  file://*) [ -n "$demo" ] || fail 'file URL outside demo'; file=$(readlink -f "${url#file://}") || fail 'demo archive'; case "$file" in /tmp/*) ;; *) fail 'demo archive outside /tmp';; esac; cp "$file" "$work/archive.zip" || fail 'demo archive' ;;
  https://*) [ -z "$demo" ] || fail 'demo requires local archive'; (ulimit -f 8192; curl --disable --fail --silent --show-error --location --proto '=https' --proto-redir '=https' --max-redirs 5 --connect-timeout 15 --max-time 90 --max-filesize 4194304 --cacert "$ca" --output "$work/archive.zip" "$url") || fail 'archive download' ;;
  *) fail 'invalid URL' ;;
 esac
 [ "$(wc -c < "$work/archive.zip")" -eq "$bytes" ] || fail 'archive size'
 result=$("$extractor" "$work/archive.zip" "$id" converter "$port" 1 "$hash") || fail 'converter extraction'
 staged=$(printf '%s\n' "$result" | sed -n 's/^PASS: //p')
 case "$staged" in /tmp/guide-extract-*/"$rel") ;; *) fail 'converter extraction path';; esac
 extracted=${staged%/$rel}
 [ -f "$staged" ] && [ ! -L "$staged" ] || fail 'converter file'
 [ "$(sha256sum "$staged" | awk '{print $1}')" = "$binary_hash" ] || { rm -rf -- "$extracted"; fail 'converter binary hash'; }
 dest="$base/$rel"; parent=${dest%/*}
 [ ! -L "$base/tools" ] && mkdir -p "$base/tools" && [ -d "$base/tools" ] || { rm -rf -- "$extracted"; fail 'invalid tools directory'; }
 [ ! -L "$parent" ] || { rm -rf -- "$extracted"; fail 'unsafe tool directory'; }
 mkdir -p "$parent" || { rm -rf -- "$extracted"; fail 'tool directory'; }
 lock="$parent/.converter-install-lock"; mkdir "$lock" || { rm -rf -- "$extracted"; fail 'converter busy'; }
 if [ -e "$dest" ] || [ -L "$dest" ]; then rmdir "$lock"; rm -rf -- "$extracted"; fail 'converter already exists'; fi
 if ! cp "$staged" "$lock/converter" || ! chmod 755 "$lock/converter"; then rm -rf -- "$lock" "$extracted"; fail 'converter staging'; fi
 if [ "$port" = paper-mario-pal ]; then
  if ! "$lock/converter" --protocol-paper-mario-pal-v1 || ! "$lock/converter" --check-central-recipe; then rm -rf -- "$lock" "$extracted"; fail 'converter protocol or recipe'; fi
 fi
 mv "$lock/converter" "$dest" || { rm -rf -- "$lock" "$extracted"; fail 'converter installation'; }
 rmdir "$lock"; rm -rf -- "$extracted"; echo 'PASS: converter installed'; exit 0
fi
jq -r --arg port "$port" '
 if .format_version != 1 or (.packages|type)!="array" then error("catalog format") else . end |
 [.packages[] | select(.port == $port and .availability == "available" and .package_format == 1)] |
 if length > 64 or (map(.id)|unique|length) != length then error("catalog IDs") else . end |
 .[] | if ((.id|type)=="string" and (.id|test("^[a-z0-9_-]{1,63}$")) and
 (.name|type)=="string" and (.name|length)>0 and (.name|length)<128 and (.name|test("[[:cntrl:]]")|not) and
 (.version|type)=="string" and (.version|test("^[0-9]{1,9}(\\.[0-9]{1,9}){0,3}$")) and
 (.url|type)=="string" and (.url|test("^(https://[^/@[:space:]]+/[^[:space:]]*|file:///tmp/[^[:space:]]+)$")) and
 (.size|type)=="number" and .size>0 and .size<=4194304 and (.size|floor)==.size and
 (.sha256|type)=="string" and (.sha256|test("^[0-9a-f]{64}$"))) then . else error("invalid package") end |
 [.id,.name,.version,.url,(.size|tostring),.sha256] | @tsv' "$work/catalog" > "$work/entries" || fail 'catalog validation'
status(){
 status=INSTALL; installed_package=-
 for mark in "$root"/*/.g314-online; do
  [ -f "$mark" ] && [ ! -L "$mark" ] || continue
  oldversion= oldhash=
  { IFS= read -r oldid && IFS= read -r oldformat && IFS= read -r oldversion && IFS= read -r oldhash; } < "$mark" || :
  if [ "$oldid" = "$1" ] && [ "$oldformat" = 1 ]; then
   [ "$status" = INSTALL ] || fail 'ambiguous installed catalog ID'
   installed_package=${mark%/.g314-online}; installed_package=${installed_package##*/}
   if [ -L "$root/$installed_package" ] || [ -L "$root/$installed_package/manifest.ini" ] || [ -L "$root/$installed_package/guide.tsv" ] || [ ! -f "$root/$installed_package/guide.tsv" ] || [ ! -f "$root/$installed_package/manifest.ini" ] || ! awk -v id="$installed_package" 'BEGIN{n=0} /^id=/{n++;if($0!="id=" id)exit 1} END{if(n!=1)exit 1}' "$root/$installed_package/manifest.ini"; then status=UNKNOWN; continue; fi
   case "$oldversion" in ''|*[!0-9.]*) status=UNKNOWN;;
   *) comparison=$(awk -v a="$oldversion" -v b="$3" 'BEGIN{na=split(a,x,".");nb=split(b,y,"."); if(na>4||nb>4){print "?";exit} for(i=1;i<=4;i++){if((i<=na && (x[i]!~/^[0-9]+$/ || length(x[i])>9)) || (i<=nb && (y[i]!~/^[0-9]+$/ || length(y[i])>9))){print "?";exit} if(x[i]+0<y[i]+0){print "<";exit} if(x[i]+0>y[i]+0){print ">";exit}} print "="}')
      case "$comparison" in '<') status=UPDATE;; '>') status=NEWER;; '=') if [ "$oldhash" = "$2" ]; then status=INSTALLED; else status=CONFLICT; fi;; *) status=UNKNOWN;; esac;; esac
  fi
 done
 if [ "$status" = INSTALL ] && [ "$1" = "${port}-standard" ] && [ -e "$root/standard" ]; then status=UNKNOWN; installed_package=standard; fi
}
TAB=$(printf '\t')
case "$action" in
 list)
  [ "$#" = 4 ] || fail 'list arguments'
  while IFS="$TAB" read -r id name version url bytes hash; do
   [ -n "$id" ] || continue; status "$id" "$hash" "$version"; printf '%s\t%s\t%s\t%s\n' "$id" "$name" "$version" "$status"
  done < "$work/entries";;
 install)
  [ "$#" = 7 ] || fail 'install arguments'
  wanted=$4 extractor=$5 installer=$6
  case "$wanted" in ''|*[!a-z0-9_-]*) fail 'invalid ID';; esac
  found=0
  while IFS="$TAB" read -r id name version url bytes hash; do
   [ "$id" = "$wanted" ] || continue; found=$((found+1))
   status "$id" "$hash" "$version"
   case "$status" in INSTALL|UPDATE) ;; *) fail "no install action for $status";; esac
   case "$url" in
    file://*) [ -n "$demo" ] || fail 'file URL outside demo'; file=$(readlink -f "${url#file://}") || fail 'demo archive'; case "$file" in /tmp/*) ;; *) fail 'demo archive outside /tmp';; esac; cp "$file" "$work/archive.zip" || fail 'demo archive';;
    https://*) [ -z "$demo" ] || fail 'demo requires local archive'; (ulimit -f 8192; curl --disable --fail --silent --show-error --location --proto '=https' --proto-redir '=https' --max-redirs 5 --connect-timeout 15 --max-time 90 --max-filesize 4194304 --cacert "$ca" --output "$work/archive.zip" "$url") || fail 'archive download';;
    *) fail 'invalid URL';;
   esac
   actual=$(wc -c < "$work/archive.zip"); [ "$actual" -eq "$bytes" ] || fail 'archive size'
   sh "$installer" "$extractor" "$root" "$work/archive.zip" "$id" "$port" 1 "$hash" "$installed_package" "$version" || fail 'installation'
  done < "$work/entries"
  [ "$found" = 1 ] || fail 'catalog ID not found';;
 *) fail 'unknown action';;
esac
