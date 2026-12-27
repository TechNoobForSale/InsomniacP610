#!/system/bin/sh
# Read, write and copy speed of the RAM, stock against overclocked.
#   rambw.sh             stock against 2249 MHz at 831.25 mV
#   rambw.sh 2184 800    stock against your own speed and voltage
# Needs an Insomniac kernel with RAM control (0.2.2 or newer) and root.
R=$P610_ROOT
D=${LAB_DIR:-/data/local/tmp}
C=$R/sys/kernel/insomniac/ram_top
[ "$(id -u)" = 0 ] || [ -n "$R" ] || { echo "This needs root (su)."; exit 1; }
[ -e $C ] || { echo "This kernel has no RAM control (0.2.2 or newer has)."; exit 1; }
exec $D/rambw $C "$@"
