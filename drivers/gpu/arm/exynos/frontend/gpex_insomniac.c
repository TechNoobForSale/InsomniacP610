// SPDX-License-Identifier: GPL-2.0
/*
 * Insomniac kernel: GPU voltages for hKtweaks, HeatGuard's limit for the GPU,
 * measurement of the real clock and a faster top speed.
 */

#include <linux/delay.h>
#include <linux/ktime.h>
#include <linux/math64.h>

#include <mali_kbase.h>
#include <device/mali_kbase_device.h>
#include <backend/gpu/mali_kbase_pm_internal.h>
#include <mali_kbase_hwaccess_time.h>

#include <gpex_clock.h>
#include <gpex_dvfs.h>
#include <gpex_pm.h>
#include <gpex_qos.h>
#include <gpex_utils.h>
#include <gpexbe_devicetree.h>

#include <soc/samsung/cal-if.h>
#include <soc/samsung/insomniac.h>

#include "../../../../soc/samsung/cal-if/fvmap.h"
#include "gpex_clock_internal.h"
#include "gpex_dvfs_internal.h"

#define GPU_STOCK_MAX	1053000

static struct _clock_info *clk_info;

static ssize_t show_volt_table(char *buf)
{
	return insomniac_volt_show(gpexbe_devicetree_get_int(g3d_cmu_cal_id), buf);
}
CREATE_SYSFS_DEVICE_READ_FUNCTION(show_volt_table)

static ssize_t set_volt_table(const char *buf, size_t count)
{
	return insomniac_volt_store(gpexbe_devicetree_get_int(g3d_cmu_cal_id), buf, count);
}
CREATE_SYSFS_DEVICE_WRITE_FUNCTION(set_volt_table)

int insomniac_gpu_levels(void)
{
	return clk_info ? clk_info->table_size : 0;
}

int insomniac_gpu_clock(int level)
{
	if (level < 0 || level >= insomniac_gpu_levels())
		return 0;

	return clk_info->table[level].clock;
}

/* 0 while the GPU is switched off */
int insomniac_gpu_cur(void)
{
	return clk_info && gpex_pm_get_power_status() ? clk_info->cur_clock : 0;
}

int insomniac_gpu_cap(int khz)
{
	if (!clk_info)
		return -ENODEV;

	return gpex_clock_lock_clock(khz ? GPU_CLOCK_MAX_LOCK : GPU_CLOCK_MAX_UNLOCK,
				     HEATGUARD_LOCK, khz);
}

/*
 * @set: speed that the driver asked for, @pll: speed that the PLL's setting
 * makes, @real: cycles that the GPU counted in 20 ms
 */
int insomniac_gpu_measure(unsigned int *set, unsigned int *pll, unsigned int *real)
{
	struct kbase_device *kbdev;
	ktime_t t0, t1;
	u64 c0, c1;

	if (!clk_info || !clk_info->kbdev)
		return -ENODEV;
	kbdev = clk_info->kbdev;

	/* switches the GPU on and keeps it on */
	kbase_pm_context_active(kbdev);
	kbase_pm_wait_for_l2_powered(kbdev);
	kbase_pm_request_gpu_cycle_counter(kbdev);
	usleep_range(1000, 1500);

	c0 = kbase_backend_get_cycle_cnt(kbdev);
	t0 = ktime_get();
	msleep(20);
	c1 = kbase_backend_get_cycle_cnt(kbdev);
	t1 = ktime_get();

	*pll = 0;
	gpex_pm_lock();
	if (gpex_pm_get_status(false))
		*pll = fvmap_read_pll(gpexbe_devicetree_get_int(g3d_cmu_cal_id));
	gpex_pm_unlock();
	*set = clk_info->cur_clock;

	kbase_pm_release_gpu_cycle_counter(kbdev);
	kbase_pm_context_idle(kbdev);

	if (c1 <= c0)
		return -EIO;
	*real = div64_u64((c1 - c0) * 1000000ULL, ktime_to_ns(ktime_sub(t1, t0)));

	return 0;
}

/*
 * Give the fastest level another speed and voltage. The level must not be in
 * use meanwhile, so the GPU is held at the second level.
 */
int insomniac_gpu_replace_top(unsigned int khz, unsigned int uV)
{
	struct dvfs_info *dvfs = gpex_utils_get_exynos_context()->dvfs;
	unsigned int old, rate = khz;
	unsigned long flags;
	int i, ret;

	if (!clk_info || !dvfs || clk_info->table_size < 2)
		return -ENODEV;

	old = clk_info->table[0].clock;

	if (khz <= clk_info->table[1].clock)
		return -EINVAL;

	/* a lock of its own: HeatGuard's has to survive this */
	ret = gpex_clock_lock_clock(GPU_CLOCK_MAX_LOCK, GPU_TOP_LOCK,
				    clk_info->table[1].clock);
	if (ret)
		return -EINVAL;
	msleep(20);

	gpex_clock_mutex_lock();
	if (clk_info->cur_clock == old) {
		ret = -EBUSY;
		goto out;
	}

	ret = fvmap_set_top_level(gpexbe_devicetree_get_int(g3d_cmu_cal_id), &rate, uV);
	if (ret)
		goto out;

	gpex_dvfs_spin_lock(&flags);
	clk_info->table[0].clock = rate;
	clk_info->table[0].voltage = uV;
	clk_info->gpu_max_clock = rate;
	clk_info->gpu_max_clock_limit = rate;
	dvfs->table[0].clock = rate;
	/* limits that name the old speed follow it */
	for (i = 0; i < NUMBER_LOCK; i++) {
		if (clk_info->user_max_lock[i] == old)
			clk_info->user_max_lock[i] = rate;
		if (clk_info->user_min_lock[i] == old)
			clk_info->user_min_lock[i] = rate;
	}
	if (clk_info->min_lock == old)
		clk_info->min_lock = rate;
	gpex_dvfs_spin_unlock(&flags);

	gpex_qos_replace_clock(old, rate);
	gpu_cooling_replace_top(rate);
out:
	gpex_clock_mutex_unlock();
	gpex_clock_lock_clock(GPU_CLOCK_MAX_UNLOCK, GPU_TOP_LOCK, 0);
	pr_info("insomniac: GPU top level %u -> %u kHz (asked for %u), %u uV: %d\n",
		old, rate, khz, uV, ret);

	return ret;
}

/*
 * The GPU starts with its stock limit. The limit is the user's own one
 * (gpu_max_clock, dvfs_max_lock), so any kernel manager can raise it.
 */
static void start_at_stock(void)
{
	int stock = GPU_STOCK_MAX;

	if (gpex_clock_get_table_idx(stock) <= 0)
		return;

	clk_info->user_max_lock_input = stock;
	clk_info->user_max_lock[SYSFS_LOCK] = stock;
	clk_info->max_lock = stock;
}

void gpex_insomniac_init(struct _clock_info *info)
{
	clk_info = info;
	start_at_stock();
	GPEX_UTILS_SYSFS_DEVICE_FILE_ADD(volt_table, show_volt_table, set_volt_table);
}
