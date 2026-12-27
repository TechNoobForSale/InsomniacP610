#!/system/bin/sh
# RAM lab: which part of a faster RAM speed kills it?
# For a kernel that has fvmap_read_pll() and fvmap_write_volt() (cal-if/fvmap.c)
# but whose own RAM control isn't active: Insomniac 0.1, or a port at its start.
# Changes one thing at a time, then the clock in the smallest steps there are.
# Everything is written to ramfind.txt before it is tried.
R=$P610_ROOT
D=${LAB_DIR:-/data/local/tmp}
P=$R/proc/insomniac_ram
LOG=$D/ramfind.txt
SEC=${SEC:-4}

[ -e $R/sys/kernel/insomniac/ram_top ] && {
	echo "This kernel changes the RAM speed itself, use ramclimb.sh instead."; exit 1; }
[ "$(id -u)" = 0 ] || [ -n "$R" ] || { echo "This needs root (su)."; exit 1; }
[ -e $P ] && { echo "Restart the tablet first."; exit 1; }
insmod $D/insomniac_ram.ko 2>&1 || { echo "The module didn't load:"; dmesg | grep insomniac | tail -3; exit 1; }
for r in $R/sys/class/regulator/regulator.*; do
	[ "$(cat $r/name 2>/dev/null)" = vdd_mif ] && RAIL=$r/microvolts
done
export RAIL

say() { echo "$@"; echo "$@" >> $LOG; sync; }

# name, PLL multiplier, uV, timings for kHz, MHz for the PHY
try() {
	say "$1"
	echo "raw $2 $3 $4 $5" > $P || { say "  the module refused it"; finish; }
	$D/ramcheck $SEC > $D/ramcheck.out 2>&1; rc=$?
	cat $D/ramcheck.out; cat $D/ramcheck.out >> $LOG; sync
	[ $rc = 0 ] || { say "  stopped here"; finish; }
	last=$1
}
finish() {
	echo stock > $P
	say "Last clean one: ${last:-none}. The RAM is back at stock now."
	exit
}

echo "RAM lab 2 $(date)" > $LOG
try "stock 2093" 483 756250 2093000 2093
try "only the voltage" 483 775000 2093000 2093
try "only the timings" 483 775000 2132000 2093
try "a slower clock, 2080" 480 775000 2093000 2093
for m in 484 485 486 487 488 489 490 491 492; do
	k=$((m * 13000 / 3))
	try "clock $((k / 1000))" $m 775000 $k 2093
done
try "only the PHY number" 483 775000 2093000 2132
try "all of 2132" 492 775000 2132000 2132
for s in 495:781250 498:787500 501:793750 504:793750 507:800000 510:806250 513:812500 516:818750 519:825000; do
	m=${s%:*}; k=$((m * 13000 / 3))
	try "all of $((k / 1000))" $m ${s#*:} $k $((k / 1000))
done
finish
