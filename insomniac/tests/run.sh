#!/bin/sh
# Runs the kernel's own table code against a copy of a device's power firmware.
#   run.sh acpm.bin      (a stock dump: no overclock active when it was made)
# Needs gcc, python3 and the python package unicorn.
[ -f "$1" ] || { echo "usage: run.sh acpm.bin"; exit 1; }
DUMP=$(realpath "$1"); HERE=$(cd "$(dirname "$0")" && pwd); SRC=$HERE/../../drivers/soc/samsung
W=$(mktemp -d); trap 'rm -rf $W' EXIT
{
	cat $HERE/mock.h
	awk '/^#define FVMAP\t/{p=1} /^int __init insomniac_ram_init/{p=0} p' $SRC/insomniac_ram.c
	cat $HERE/ram.c
} > $W/ram.c
{
	cat $HERE/mock.h $HERE/mock_road.h
	awk '/^#define FVMAP\t/{p=1} /^int __init insomniac_road_init/{p=0} p' $SRC/insomniac_road.c
	cat $HERE/road.c
} > $W/road.c
{
	echo '#define GPU_TEST'
	cat $HERE/mock.h
	sed -n '/^#define FVMAP_SPARE\t/,/^static const struct fvmap_extra gpu_extra/p' $SRC/cal-if/fvmap.c
	sed -n '/^static const struct fvmap_extra gpu_extra/,/^};/p' $SRC/cal-if/fvmap.c | sed 1d
	sed -n '/insomniac-sram-begin/,/insomniac-sram-end/p' $SRC/cal-if/fvmap.c
	cat $HERE/gpu.c
} > $W/gpu.c
{
	cat $HERE/mock_gpu.h
	for f in gpex_dvfs_internal.h gpu_dvfs_governor.h gpu_dvfs_governor.c; do
		sed '/^#include/d' $SRC/../../gpu/arm/exynos/frontend/$f
	done
	cat $HERE/governors.c
} > $W/governors.c
{
	cat $HERE/mock_cpu.h
	for f in 'static bool static_governor' 'static unsigned int index_to_freq' \
		'static unsigned int apply_pm_qos' 'static int update_freq' \
		'static int __exynos_cpufreq_target' 'static int exynos_cpufreq_target' \
		'static void force_freq' 'static void unforce_freq' '#define SUSPEND_TRIES' \
		'static int __exynos_cpufreq_suspend' 'static int __exynos_cpufreq_resume'; do
		awk -v f="$f" 'index($0,f)==1{p=1} p{print} p&&(/^}/||/^#define/){exit}' \
			$SRC/../../cpufreq/exynos-acme.c
	done
	cat $HERE/cpu_restart.c
} > $W/cpu_restart.c
for t in ram road gpu governors cpu_restart; do
	gcc -g -Wall -Wno-unused -fsanitize=address,undefined -o $W/$t $W/$t.c || exit 1
done
echo "== RAM table and the logic after the boot"; $W/ram "$DUMP" || exit 1
mkdir $W/roads
echo "== Roads to the RAM"; $W/road "$DUMP" $W/roads || exit 1
python3 $HERE/road_switches.py "$DUMP" $W/roads || exit 1
echo "== GPU table"; cd $W && $W/gpu "$DUMP" || exit 1
echo "== GPU governors"; $W/governors || exit 1
echo "== CPU clocks before a restart and sleep"; $W/cpu_restart || exit 1
python3 $HERE/gpu_switches.py "$DUMP" $W
