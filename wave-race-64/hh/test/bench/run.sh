# run.sh <y|k> <program> <name> VAR=..: a level, unpaced to retrace AT, then in real time to X
g=$1; B=$2; n=$3; shift 3; R=/home/user/recomp-private
if [ $g = k ]; then s=$R/kirby64-miyoo; t=/tmp/kp; r=$s/tools/test/run.sh; export KB=/tmp/kp; else s=$R/yoshistory-miyoo; t=/tmp/yp; r=/tmp/yp/run.sh; fi
PCB=$B TMO=${TMO:-75} bash $r pc $t/o/$n "PADSCRIPT=$(python3 $s/tools/soak_script.py level 9000)" PACE_FROM=${AT:-5000} GAPLOG=1 LOGVERBOSE=1 DUMP_EVERY=1000000 EXIT_AT=${X:-7400} SIMPANEL=59.763 "$@"
