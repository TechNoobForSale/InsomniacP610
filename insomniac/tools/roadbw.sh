#!/system/bin/sh
# How much do the faster roads from the CPU and the GPU to the RAM bring?
#   sh roadbw.sh			800 against 936 MHz
#   sh roadbw.sh "stock" "962 812"	your own settings, MHz and mV
# Takes about 40 seconds. Keep the screen on and don't touch the device.
D=$(cd "$(dirname "$0")" && pwd)
R=$P610_ROOT
K=$R/sys/kernel/insomniac
[ "$(id -u)" = 0 ] || { echo "This needs root (su)."; exit 1; }
[ -e $K/road ] || { echo "This needs the Insomniac kernel 1.1.0 or newer."; exit 1; }
up=$(cut -d. -f1 $R/proc/uptime)
[ "$up" -lt 105 ] && { echo "Waiting for the overclock after the start"; sleep $((105 - up)); }
cat $K/version $K/ram_top $K/road $K/road_boot
for r in $R/sys/class/regulator/regulator.*; do
	[ "$(cat $r/name 2>/dev/null)" = vdd_int ] && export RAIL=${r#$R}/microvolts
done
[ $# -gt 0 ] || set -- stock 936
chmod 755 $D/roadbw
echo roadbw > $R/sys/power/wake_lock
$D/roadbw compare 5 "$@"
rc=$?
echo roadbw > $R/sys/power/wake_unlock
echo "after the test: $(cat $K/road)"
exit $rc
