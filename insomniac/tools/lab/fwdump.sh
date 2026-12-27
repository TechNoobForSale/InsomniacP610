#!/system/bin/sh
# Exynos 9610/9611: read-only copy of the power firmware and of the bootloader's
# speed/voltage tables. Every part is saved before the next one starts.
R=$P610_ROOT
D=$R/data/local/tmp
OUT=$D/p610_fw
P=$R/proc/insomniac_fw
exec 2>&1

[ "$(id -u)" = 0 ] || { echo "This needs root (su)."; exit 1; }
rm -rf $OUT; mkdir -p $OUT || exit 1

pack() { tar -C $D -cf $D/p610_fw.tar p610_fw && chmod 644 $D/p610_fw.tar; sync; }

echo "1/4 supplies"
for r in $R/sys/class/regulator/regulator.*; do
	echo "$(cat $r/name) $(cat $r/microvolts 2>/dev/null)"
done > $OUT/rails.txt
pack
echo "2/4 loading the copy module"; sync
[ -e $P ] || insmod $D/insomniac_fw.ko || { echo "The module didn't load:"; dmesg | tail -3; exit 1; }
dmesg | grep insomniac_fw > $OUT/info.txt
echo "3/4 bootloader tables"; sync
cat $P/ect > $OUT/ect.bin; pack
echo "4/4 power firmware"; sync
dd if=$P/acpm of=$OUT/acpm.bin bs=4096 2>/dev/null; pack
[ -n "$R" ] || rmmod insomniac_fw
ls -l $OUT | awk 'NF > 5 {print "  " $5, $NF}'
echo "Done: /data/local/tmp/p610_fw.tar"
