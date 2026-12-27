#!/system/bin/sh
# How fast does the RAM of this device go? Climbs from 2093 to 2249 MHz in steps
# of about 9 MHz, checks the memory at each one and stops at the first error.
#   ramclimb.sh        with the voltages below
#   ramclimb.sh 25     the same with 25 mV more (or -25: less) at every step
# A speed that is too fast freezes the device. Every line is saved before it is
# tried, so after a restart the last line of ramclimb.txt names the culprit.
R=$P610_ROOT
D=${LAB_DIR:-/data/local/tmp}
T=$R/sys/kernel/insomniac/ram_top
LOG=$D/ramclimb.txt
SEC=${SEC:-6}
ADD=${1:-0}
STEPS="2132:775000 2141:781250 2149:787500 2158:793750 2167:793750 2175:800000
2184:800000 2193:806250 2201:806250 2210:812500 2219:812500 2227:818750
2236:825000 2245:825000 2249:831250"

[ "$(id -u)" = 0 ] || [ -n "$R" ] || { echo "This needs root (su)."; exit 1; }
[ -e $T ] || { echo "This kernel has no RAM control (0.2.2 or newer has)."; exit 1; }
for r in $R/sys/class/regulator/regulator.*; do
	[ "$(cat $r/name 2>/dev/null)" = vdd_mif ] && RAIL=$r/microvolts
done
export RAIL

say() { echo "$@"; echo "$@" >> $LOG; sync; }
check() {
	$D/ramcheck $SEC > $D/ramcheck.out 2>&1; rc=$?
	cat $D/ramcheck.out; cat $D/ramcheck.out >> $LOG; sync
	return $rc
}

echo "RAM climb $(date)" > $LOG
say "stock"
echo stock > $T || exit 1
check || { say "Errors at stock speed: nothing was changed."; exit 1; }
good=
for s in $STEPS; do
	mhz=${s%:*}; uv=$((${s#*:} + ADD * 1000))
	say "trying $mhz at $uv uV"
	echo "$mhz $uv" > $T || { say "  the kernel refused it"; break; }
	check || { say "  stopped here"; break; }
	good=$mhz
done
echo stock > $T
say "Clean up to: ${good:-only stock}. The RAM is at stock now, until the next restart."
