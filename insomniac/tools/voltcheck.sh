#!/system/bin/sh
# Insomniac P610: does the chip follow the voltages in hKtweaks?
# For each part: hold a middle speed, read the real supply voltage from the
# power chip, lower that one speed by 25 mV, read again, put it back, read again.
R=$P610_ROOT
CPU=$R/sys/devices/system/cpu/cpufreq
MIF=$R/sys/class/devfreq/17000010.devfreq_mif
GPU=$R/sys/devices/platform/11500000.mali
KG=$R/sys/kernel/gpu
INS=$R/sys/kernel/insomniac
STEP=25000

[ -e "$INS/version" ] || { echo "This needs the Insomniac kernel and root (su)."; exit 1; }

rail() {	# name -> its file
	for r in $R/sys/class/regulator/regulator.*; do
		[ "$(cat $r/name 2>/dev/null)" = "$1" ] && { echo $r/microvolts; return; }
	done
}
table() {	# file kHz -> uV
	while read -r f v; do [ "$f" = "$2" ] && echo "$v"; done < "$1"
}

JOBS=
load() {	# keep a core busy so its cluster stays on
	taskset $1 sh -c 'while :; do :; done' >/dev/null 2>&1 &
	JOBS="$JOBS $!"
}
unload() { [ -n "$JOBS" ] && kill $JOBS 2>/dev/null; JOBS=; }

cpu_limits() {	# policy min max, in an order that is always allowed
	cat $CPU/$1/cpuinfo_min_freq > $CPU/$1/scaling_min_freq
	echo $3 > $CPU/$1/scaling_max_freq
	echo $2 > $CPU/$1/scaling_min_freq
}
hold() {	# part kHz
	case $1 in
	big)	cpu_limits policy4 $2 $2 ;;
	little)	cpu_limits policy0 $2 $2 ;;
	ram)	printf '0x%08x' 419000 >&5; printf '0x%08x' $2 >&6; printf '0x%08x' $2 >&5 ;;
	gpu)	echo 0 > $KG/gpu_min_clock; echo $2 > $KG/gpu_max_clock; echo $2 > $KG/gpu_min_clock ;;
	esac
	sleep 0.3
}
speed() {
	case $1 in
	big)	cat $CPU/policy4/scaling_cur_freq ;;
	little)	cat $CPU/policy0/scaling_cur_freq ;;
	ram)	cat $MIF/cur_freq ;;
	gpu)	cat $KG/gpu_clock ;;
	esac
}
measure() {	# part kHz railfile -> uV, only while the part really runs at that speed
	n=0
	while [ $n -lt 25 ]; do
		a=$(speed $1); v=$(cat $3); b=$(speed $1)
		[ "$a" = "$2" ] && [ "$b" = "$2" ] && { echo $v; return; }
		n=$((n+1)); sleep 0.04
	done
	echo 0
}

PART=; OLD=
restore() {
	trap - EXIT INT TERM HUP
	[ -n "$PART" ] && [ -n "$OLD" ] && echo "$KHZ $OLD" > $FILE
	unload
	cpu_limits policy4 $B0 $B1
	cpu_limits policy0 $L0 $L1
	echo 0 > $KG/gpu_min_clock; echo $G1 > $KG/gpu_max_clock
	[ "$G0" != 260000 ] && echo $G0 > $KG/gpu_min_clock
	exec 5>&- 6>&-
}
B0=$(cat $CPU/policy4/scaling_min_freq); B1=$(cat $CPU/policy4/scaling_max_freq)
L0=$(cat $CPU/policy0/scaling_min_freq); L1=$(cat $CPU/policy0/scaling_max_freq)
G0=$(cat $KG/gpu_min_clock); G1=$(cat $KG/gpu_max_clock)
trap 'restore; exit 1' INT TERM HUP
trap restore EXIT

check() {	# part kHz other_kHz voltage_file rail_name
	PART=$1; KHZ=$2; FILE=$4
	OLD=$(table $FILE $KHZ)
	REG=$(rail $5)
	if [ -z "$OLD" ] || [ -z "$REG" ]; then
		echo "$1: can't check (table '$OLD', supply '$REG')"; PART=; return
	fi
	hold $1 $KHZ; v1=$(measure $1 $KHZ $REG)
	echo "$KHZ $((OLD-STEP))" > $FILE; now=$(table $FILE $KHZ)
	hold $1 $3; hold $1 $KHZ; v2=$(measure $1 $KHZ $REG)
	echo "$KHZ $OLD" > $FILE
	hold $1 $3; hold $1 $KHZ; v3=$(measure $1 $KHZ $REG)
	PART=
	d=$((v1-v2)); e=$((v3-v1))
	if [ $v1 = 0 ] || [ $v2 = 0 ] || [ $v3 = 0 ]; then w="didn't hold the speed, no verdict"
	elif [ "$now" != "$((OLD-STEP))" ]; then w="the table refused the change"
	elif [ $d -ge 18000 ] && [ $d -le 32000 ] && [ ${e#-} -le 6250 ]; then w="FOLLOWS"
	elif [ $d -ge -6250 ] && [ $d -le 6250 ]; then w="IGNORES the change"
	else w="unclear"
	fi
	echo "$1 $((KHZ/1000)) MHz | table $OLD | real $v1 | table -$STEP: real $v2 | back: real $v3 | $w"
}

echo "$(cat $INS/version), all voltages in uV"
load 10; load 01
check big 1976000 936000 $CPU/mp-cpufreq/cluster1_volt_table vdd_cpucl1
check little 1534000 403000 $CPU/mp-cpufreq/cluster0_volt_table vdd_cpucl0
unload
cpu_limits policy4 $B0 1144000; cpu_limits policy0 $L0 $L1
exec 5>$R/dev/bus_throughput 6>$R/dev/bus_throughput_max
check ram 1539000 1014000 $MIF/volt_table vdd_mif
exec 5>&- 6>&-
# the clock read-out switches the GPU on
sh -c "while :; do cat $INS/clocks; done" >/dev/null 2>&1 &
JOBS=$!
check gpu 572000 338000 $GPU/volt_table vdd_g3d
unload
echo done
