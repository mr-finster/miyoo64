# link.sh <tree> <game dir> <program> <out>: the PC build with gfx_sdl12.c and the stand-in SDL in place of gfx_null.c
B=$(cd "$(dirname "$0")" && pwd); T=$1; G=$2; P=$3; O=$4; cd $T
M="make -f src/$G/hh/Makefile.handheld GEN=$T/gen PLAT=pc BUILD_DIR=$T/pc"
$M -j2 2>&1 | grep -E ' error|undefined'
mv $T/pc/hh/gfx_gfx_null.o $T/pc/null.keep
make -n -f src/$G/hh/Makefile.handheld GEN=$T/gen PLAT=pc BUILD_DIR=$T/pc > $T/pc/n.txt; mv $T/pc/null.keep $T/pc/hh/gfx_gfx_null.o
C=$(grep 'gfx_null.c' $T/pc/n.txt | grep -v '^echo' | head -1)
C="${C/-MMD/-DTARGET_MIYOO -DHANDHELD -MMD}"
echo "$C" | sed 's#gfx_null\.c#gfx_sdl12.c#g; s#-o [^ ]*#-o '$T/pc/sdl12b.o'#; s#gfx_gfx_null\.[do]#sdl12b.d#g' > $T/pc/cc.sh
bash $T/pc/cc.sh 2>&1 | grep -E 'error' ; gcc -m32 -O2 -w -c -o $T/pc/shim.o $B/sdlshim.c
L=$(grep -- "-o $T/pc/$P " $T/pc/n.txt | tail -1)
N=$(echo "$L" | tr ' ' '\n' | grep 'gfx_null.o'); [ -f $T/pc/stubs.o ] && S=$T/pc/stubs.o
echo "${L/$N/$T/pc/sdl12b.o $T/pc/shim.o $S}" | sed "s#-o $T/pc/$P #-o $O #" > $T/pc/ld.sh; bash $T/pc/ld.sh 2>&1 | grep -o 'undefined reference to.*\|multiple def.*' | sort | uniq -c; tail -c 300 $T/pc/cc.sh
ls -la $O
