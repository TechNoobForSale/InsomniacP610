// SPDX-License-Identifier: GPL-2.0
/*
 * Insomniac kernel for the Galaxy Tab S6 Lite: a faster top speed for the RAM.
 *
 * The power firmware (ACPM) looks up the clock generator's multiplier, the
 * voltage and the controller's timings of a RAM speed in its SRAM on every
 * switch. Writing /sys/kernel/insomniac/ram_top replaces them for the fastest
 * speed, while the RAM runs at a slower one. The rest of the system goes on
 * calling that speed 2093000.
 *
 * The RAM always starts at stock. BOOT_WAIT seconds later the kernel sets the
 * speed in /sys/kernel/insomniac/ram_boot, but not when the last run ended in a
 * crash: then the RAM stays at stock until the next ordinary restart.
 *
 * The register that tells the PHY its speed stays at 2093 MHz: the PHY's
 * training belongs to that number, and any other one hangs the memory.
 */

#include <linux/delay.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/mutex.h>
#include <linux/pm_qos.h>
#include <linux/sec_debug.h>
#include <linux/suspend.h>
#include <linux/sysfs.h>
#include <linux/workqueue.h>
#include <dt-bindings/clock/exynos9610.h>
#include <soc/samsung/insomniac.h>

#include "cal-if/fvmap.h"

/* offsets in the firmware's SRAM */
#define FVMAP		0x12400
#define DIRECTORY	0x130f0
#define TOP_PLL		0x1250c		/* M << 16 | P << 8 | S of level 0 */
#define TOP_RATE	0x125cc
#define TOP_VOLT	0x125d0
#define TOP_TIMING	0x131a0
#define TOP_PHY		0x13548

#define STOCK_KHZ	2093000
#define STOCK_M		483		/* RAM clock = 26 MHz * M / 3 / 2 */
#define MAX_M		519		/* the PLL ends at 4500 MHz */
#define MAX_KHZ		2249000
#define PLL_WORD(m)	((m) << 16 | 0x300)
#define M_KHZ(m)	((m) * 13000 / 3)
#define PHY_WORD	0x82da1f80
#define SAFE_KHZ	1539000		/* the RAM waits here during a change */
#define MIN_UV		700000
#define MAX_UV		850000
#define VOLT_STEP	6250

/* set after the boot; every step up to here ran clean at this voltage */
#define BOOT_M		519		/* 2249 MHz */
#define BOOT_UV		831250
#define BOOT_WAIT	90		/* s after the kernel's start */

/*
 * Controller timings of the fastest speed. The formulas were recovered from
 * the 11 sets that the bootloader leaves in the SRAM and give the stock set
 * for 2093 MHz bit by bit.
 */
#define RAM_WORDS	18

static const u32 ram_stock[RAM_WORDS] = {
	0x0000000b, 0x00510041, 0x000cb200, 0x00005330, 0x006a1615, 0x4a93262c,
	0x00108328, 0x20281512, 0x08031c08, 0x00860b0b, 0x0f84083b, 0x00111441,
	0x98100804, 0x00010358, 0x240ce24e, 0x0003f7a0, 0x03000300, 0x00000043,
};

/* ns10: tenths of a nanosecond. The controller counts four RAM clocks as one. */
static u32 cyc4(u32 ns10, u32 khz)
{
	return (ns10 * (khz / 1000) + 39999) / 40000;
}

/* the same, counted in single RAM clocks */
static u32 cyc1(u32 ns10, u32 khz)
{
	return (ns10 * (khz / 1000) + 9999) / 10000;
}

/* @lat: extra controller clocks before read data is taken over (0 = stock) */
static void ram_timing(u32 khz, u32 lat, u32 *w)
{
	int i;

	for (i = 0; i < RAM_WORDS; i++)
		w[i] = ram_stock[i];

	w[0] = cyc4(200, khz);
	w[3] = cyc4(1575, khz) << 8 | cyc4(900, khz);
	w[4] = cyc4(100, khz) << 20 | cyc4(180, khz) << 16 |
		cyc4(420, khz) << 8 | cyc4(400, khz);
	w[5] = cyc4(1400, khz) << 24 | cyc4(2800, khz) << 16 |
		cyc4(725, khz) << 8 | cyc4(840, khz);
	w[7] = (w[7] & ~0xff00) | cyc4(400, khz) << 8;
	w[10] += lat;
	w[12] = (cyc4(2875, khz) + 1) << 24 | cyc4(300, khz) << 16 |
		cyc4(150, khz) << 8 | cyc4(75, khz);
	w[13] = cyc1(75, khz) << 12 | cyc1(250, khz) << 4 | 8;
}


struct ram_top {
	u32 m;		/* PLL multiplier */
	u32 lat;	/* extra read latency */
	u32 uV;
};

static void __iomem *sram;
static u32 stock_uV;
static struct ram_top cur, asleep;
static struct ram_top boot = { BOOT_M, 0, BOOT_UV };
static bool sleeping;		/* between the notifications of a deep sleep */
static DEFINE_MUTEX(ram_lock);
static struct pm_qos_request qos_max;

static u32 rd(u32 off) { return __raw_readl(sram + off); }
static void wr(u32 off, u32 v) { __raw_writel(v, sram + off); }

static bool holds(const struct ram_top *t)
{
	u32 w[RAM_WORDS];
	int i;

	ram_timing(M_KHZ(t->m), t->lat, w);
	for (i = 0; i < RAM_WORDS; i++)
		if (rd(TOP_TIMING + i * 4) != w[i])
			return false;

	return rd(TOP_PLL) == PLL_WORD(t->m) && rd(TOP_PHY) == PHY_WORD &&
		rd(TOP_RATE) == STOCK_KHZ;
}

static void put(const struct ram_top *t)
{
	u32 w[RAM_WORDS];
	int i;

	ram_timing(M_KHZ(t->m), t->lat, w);
	for (i = 0; i < RAM_WORDS; i++)
		wr(TOP_TIMING + i * 4, w[i]);
	wr(TOP_PLL, PLL_WORD(t->m));
	/* a read makes sure that the writes have arrived */
	rd(TOP_PLL);
}

static u32 ram_now(void)
{
	return fvmap_read_pll(ACPM_DVFS_MIF) / 2;	/* the RAM halves it */
}

static int set_top(const struct ram_top *t)
{
	struct ram_top stock = { STOCK_M, 0, stock_uV };
	int n, slow = 0, ret = 0;

	/* nobody may use the fastest speed while its row changes */
	pm_qos_update_request(&qos_max, SAFE_KHZ);
	for (n = 0; n < 100 && slow < 3; n++) {
		msleep(10);
		slow = ram_now() <= SAFE_KHZ + 2000 ? slow + 1 : 0;
	}
	if (slow < 3) {
		ret = -EBUSY;
		goto out;
	}

	ret = fvmap_write_volt(ACPM_DVFS_MIF, STOCK_KHZ, t->uV);
	if (!ret) {
		put(t);
		cur = *t;
		if (!holds(t))
			ret = -EIO;
	}
	if (ret) {
		put(&stock);
		fvmap_write_volt(ACPM_DVFS_MIF, STOCK_KHZ, stock_uV);
		cur = stock;
		if (!holds(&stock)) {
			pr_err("insomniac: the RAM table doesn't take the stock values, staying at %d kHz\n",
				SAFE_KHZ);
			return ret;
		}
	}
out:
	pm_qos_update_request(&qos_max, PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE);
	return ret;
}

static ssize_t ram_top_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	ssize_t len;

	mutex_lock(&ram_lock);
	len = scnprintf(buf, PAGE_SIZE,
		"top %u kHz %u uV +%u, running at %u kHz now (stock %u kHz %u uV)%s\n",
		cur.m == STOCK_M ? STOCK_KHZ : M_KHZ(cur.m), rd(TOP_VOLT), cur.lat,
		ram_now(), STOCK_KHZ, stock_uV, holds(&cur) ? "" : " TABLE CHANGED");
	mutex_unlock(&ram_lock);

	return len;
}

/* "<MHz> <mV> [extra latency]" or "stock"; kHz and uV work as well */
static int parse_top(const char *buf, struct ram_top *t)
{
	u32 mhz, volt;

	t->m = STOCK_M;
	t->lat = 0;
	t->uV = stock_uV;
	if (sysfs_streq(buf, "stock"))
		return 0;

	if (sscanf(buf, "%u %u %u", &mhz, &volt, &t->lat) < 2)
		return -EINVAL;
	if (mhz > 100000)
		mhz /= 1000;
	if (volt < 10000)
		volt *= 1000;
	if (mhz < STOCK_KHZ / 1000 || mhz > MAX_KHZ / 1000 || t->lat > 4 ||
	    volt < MIN_UV || volt > MAX_UV)
		return -EINVAL;
	/* the nearest speed that the PLL can make, 4.33 MHz apart */
	t->m = clamp_t(u32, (mhz * 6 + 13) / 26, STOCK_M, MAX_M);
	/* nearest step, so that 812 means 812.5 mV */
	t->uV = rounddown(volt + VOLT_STEP / 2, VOLT_STEP);

	return 0;
}

/************************************************************************
 *			The speed after the boot			*
 ************************************************************************/
static enum { BOOT_WAITS, BOOT_DONE, BOOT_FAILED, BOOT_CRASHED, BOOT_OFF } boot_state;
static const char * const boot_text[] = {
	"waiting", "applied", "failed", "skipped, the last run crashed",
	"not used, ram_top was written",
};
static int boot_tries;

static void boot_fn(struct work_struct *work);
static DECLARE_DELAYED_WORK(boot_work, boot_fn);

static void boot_fn(struct work_struct *work)
{
	int ret = -EBUSY;

	mutex_lock(&ram_lock);
	if (boot_state != BOOT_WAITS)
		goto out;
	if (!sleeping)
		ret = set_top(&boot);
	if (ret == -EBUSY && ++boot_tries < 10) {
		schedule_delayed_work(&boot_work, 10 * HZ);
		goto out;
	}
	boot_state = ret ? BOOT_FAILED : BOOT_DONE;
	pr_info("insomniac: RAM after the boot: %u kHz %u uV: %d\n",
		M_KHZ(boot.m), boot.uV, ret);
out:
	mutex_unlock(&ram_lock);
}

/* did the last run end by itself: panic, watchdog, held keys, lost power? */
bool __init insomniac_last_run_crashed(void)
{
	switch (reset_reason) {
	case RR_S:
	case RR_W:
	case RR_D:
	case RR_K:
	case RR_M:
	case RR_P:
	case RR_T:
		return true;
	}

	return false;
}

static ssize_t ram_boot_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	ssize_t len;

	mutex_lock(&ram_lock);
	len = scnprintf(buf, PAGE_SIZE, "%u kHz %u uV +%u, %d s after the start: %s (last reset %u)\n",
		boot.m == STOCK_M ? STOCK_KHZ : M_KHZ(boot.m), boot.uV, boot.lat,
		BOOT_WAIT, boot_text[boot_state], reset_reason);
	mutex_unlock(&ram_lock);

	return len;
}

/* takes the same words as ram_top; a later write is carried out at once */
static ssize_t ram_boot_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	struct ram_top t;
	int ret = parse_top(buf, &t);

	if (ret)
		return ret;

	mutex_lock(&ram_lock);
	boot = t;
	if (boot_state == BOOT_DONE || boot_state == BOOT_FAILED) {
		boot_state = BOOT_WAITS;
		boot_tries = 0;
		schedule_delayed_work(&boot_work, 0);
	}
	mutex_unlock(&ram_lock);

	return count;
}

static struct kobj_attribute ram_boot_attr = __ATTR_RW(ram_boot);

static ssize_t ram_top_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	struct ram_top t;
	int ret = parse_top(buf, &t);

	if (ret)
		return ret;

	mutex_lock(&ram_lock);
	if (boot_state == BOOT_WAITS)
		boot_state = BOOT_OFF;
	ret = sleeping ? -EBUSY : set_top(&t);
	mutex_unlock(&ram_lock);
	pr_info("insomniac: RAM top %u kHz %u uV +%u: %d\n",
		t.m == STOCK_M ? STOCK_KHZ : M_KHZ(t.m), t.uV, t.lat, ret);

	return ret ? ret : count;
}

static struct kobj_attribute ram_top_attr = __ATTR_RW(ram_top);

/*
 * After deep sleep the firmware starts the RAM anew with the values of the
 * fastest speed as a reference, so the tablet goes to sleep with stock ones.
 */
static int ram_pm(struct notifier_block *nb, unsigned long event, void *unused)
{
	struct ram_top stock = { STOCK_M, 0, stock_uV };
	int ret = NOTIFY_OK;

	mutex_lock(&ram_lock);
	if (event == PM_SUSPEND_PREPARE)
		sleeping = true;
	else if (event == PM_POST_SUSPEND)
		sleeping = false;

	if (event == PM_SUSPEND_PREPARE && (cur.m != STOCK_M || cur.lat)) {
		asleep = cur;
		asleep.uV = rd(TOP_VOLT);	/* an app may have changed it */
		if (set_top(&stock)) {
			asleep.m = 0;
			ret = NOTIFY_BAD;
		}
	} else if (event == PM_POST_SUSPEND && asleep.m) {
		set_top(&asleep);
		asleep.m = 0;
	}
	mutex_unlock(&ram_lock);

	return ret;
}

static struct notifier_block ram_pm_nb = { .notifier_call = ram_pm };

int __init insomniac_ram_init(struct kobject *kobj)
{
	if (!sram_fvmap_base)
		return -ENODEV;
	sram = sram_fvmap_base - FVMAP;

	/* only touch the tables that were analysed */
	stock_uV = rd(TOP_VOLT);
	cur.m = STOCK_M;
	cur.uV = stock_uV;
	if (rd(DIRECTORY) != 0xac2 || rd(DIRECTORY + 4) != TOP_TIMING - 0x13000 ||
	    rd(DIRECTORY + 8) != RAM_WORDS || rd(DIRECTORY + 12) != 11 ||
	    !holds(&cur) || stock_uV < MIN_UV || stock_uV > MAX_UV) {
		pr_err("insomniac: unknown RAM table (pll %x rate %u volt %u timing %x phy %x)\n",
			rd(TOP_PLL), rd(TOP_RATE), stock_uV, rd(TOP_TIMING), rd(TOP_PHY));
		return -ENODEV;
	}

	pm_qos_add_request(&qos_max, PM_QOS_BUS_THROUGHPUT_MAX,
				PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE);
	register_pm_notifier(&ram_pm_nb);

	if (insomniac_last_run_crashed())
		boot_state = BOOT_CRASHED;
	else
		schedule_delayed_work(&boot_work, BOOT_WAIT * HZ);

	return sysfs_create_file(kobj, &ram_top_attr.attr) ?:
		sysfs_create_file(kobj, &ram_boot_attr.attr);
}
