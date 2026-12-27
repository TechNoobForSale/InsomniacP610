#!/system/bin/sh
# Changes the RAM speed that the Insomniac kernel sets 90 seconds after every start.
#   ramboot.sh 2249 800    your own speed (MHz) and voltage (mV)
#   ramboot.sh stock       no RAM overclock after a start
#   ramboot.sh default     back to the kernel's own 2249 MHz at 831.25 mV
#   ramboot.sh             shows what is set
A=${ADB_DIR:-/data/adb}
S=$A/service.d/insomniac-ram.sh
K=$P610_ROOT/sys/kernel/insomniac
[ "$(id -u)" = 0 ] || { echo "This needs root (su)."; exit 1; }
[ -e $K/ram_boot ] || { echo "This kernel has no RAM control (0.2.2 or newer has)."; exit 1; }
case "$1" in
"")	SET= ;;
default)	SET="2249 831"; rm -f $S ;;
stock)	SET=stock ;;
*)	SET="$1 $2" ;;
esac
if [ -n "$SET" ]; then
	echo "$SET" > $K/ram_boot || { echo "The kernel refused '$SET'. Limits: 2093-2249 MHz, 700-850 mV."; exit 1; }
	if [ "$1" != default ]; then
		mkdir -p $A/service.d
		printf '#!/system/bin/sh\n# made by ramboot.sh, "ramboot.sh default" removes it\necho "%s" > %s\n' "$SET" $K/ram_boot > $S
		chmod 755 $S
	fi
	sleep 2
fi
echo "after a start: $(cat $K/ram_boot)"
echo "now: $(cat $K/ram_top)"
