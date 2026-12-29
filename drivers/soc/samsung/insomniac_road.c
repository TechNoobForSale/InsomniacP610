// SPDX-License-Identifier: GPL-2.0
/*
 * Insomniac kernel for the Galaxy Tab S6 Lite: faster roads to the RAM.
 *
 * The CPU reaches the RAM through a CCI-550 (clock CORE_CCI), the GPU through
 * its port of the TREX_D_CORE crossbar (CORE_G3D). Both are 16 bytes wide and
 * run at 800 MHz, no matter how fast the RAM is. The power firmware (ACPM)
 * keeps their sources in the row of the RAM speed. For the fastest speed this
 * driver takes both from PLL_MMC, which nobody else needs then, and lets an
 * unused setting of that PLL give them up to 1196 MHz. All other RAM speeds
 * and the road of the screen, the camera and the video codec stay as they are.
 *
 * The roads are fed by VDD_INT. The firmware asks for the voltage of INT's
 * 533 MHz while the RAM is at 1794 MHz or above, so that row carries it.
 *
 * Like the RAM the roads start at stock and get faster some time after the
 * boot, but not when the last run ended in a crash.
 */

#include <linux/delay.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/mutex.h>
#include <linux/pm_qos.h>
#include <linux/suspend.h>
#include <linux/sysfs.h>
#include <linux/workqueue.h>
#include <dt-bindings/clock/exynos9610.h>
#include <soc/samsung/insomniac.h>

#include "cal-if/fvmap.h"

/* offsets in the firmware's SRAM */
#define FVMAP		0x12400
#define MIF_ROW0	(FVMAP + 0x168)	/* PLL_MIF, PLL_MMC, 4 sources, 4 dividers */
#define MMC_PLL0	(FVMAP + 0x140)	/* settings of PLL_MMC, M << 16 | P << 8 | S */
#define MMC_PLL8	(MMC_PLL0 + 8 * 4)	/* no row uses this one */
#define INT_ROW1	(FVMAP + 0x26c)	/* 533000 kHz, its voltage */

#define PLL_800		0x001f0100
#define PLL_UNUSED	0x007e0300	/* what the bootloader leaves there */
#define INT_KHZ		533000

/* CMU_TOP */
#define CMU_TOP		0x12100000
#define PLL_MMC		0x100
#define PLL_MMC_K	0x10c
#define PLL_SHARED0	0x120
#define PLL_SHARED1	0x140
#define MUX_BUS		0x1018
#define MUX_CCI		0x101c
#define MUX_G3D		0x1020
#define MUX_AUD_CPU	0x1034
#define MUX_EMMC	0x1044
#define MUX_HPM		0x1058
#define MUX_BUSP	0x1070
#define DIV_CCI		0x1824
#define DIV_G3D		0x1828
#define DIV_MMC		0x18a4		/* halves PLL_MMC for the roads */
#define FROM_MMC	3

#define SAFE_KHZ	1539000		/* the RAM waits here during a change */
#define STOCK_MHZ	800
#define MIN_MHZ		832
#define MAX_MHZ		1196		/* the PLL ends at 1200 */
#define STEP_MHZ	26
#define MAX_UV		912500
#define VOLT_STEP	6250

/* set after the boot */
#define BOOT_MHZ	936
#define BOOT_WAIT	95		/* s after the start, the RAM is done then */

struct road {
	u32 mhz;
	u32 uV;		/* VDD_INT while the RAM is fast */
};

static void __iomem *sram, *cmu;
static struct road stock = { STOCK_MHZ, 0 };
static struct road cur, asleep, boot;
static bool sleeping;		/* between the notifications of a deep sleep */
static DEFINE_MUTEX(road_lock);
static struct pm_qos_request qos_max;

static u32 rd(u32 off) { return __raw_readl(sram + off); }
static void wr(u32 off, u32 v) { __raw_writel(v, sram + off); }
static u32 mux(u32 off) { return readl(cmu + off) & 7; }

/* Samsung's own slope, 62.5 mV for 133 MHz, on top of this tablet's stock */
static u32 road_uV(u32 mhz)
{
	return mhz == STOCK_MHZ ? stock.uV :
		stock.uV + roundup((mhz - STOCK_MHZ) * 469, VOLT_STEP);
}

/* the first two words of the RAM's fastest row, and the PLL setting */
static void road_words(u32 mhz, u32 *w)
{
	bool fast = mhz != STOCK_MHZ;

	w[0] = fast ? 8 << 8 | FROM_MMC << 24 : 0;
	w[1] = 1 << 16 | (fast ? FROM_MMC : 0);
	w[2] = fast ? mhz / STEP_MHZ << 16 | 0x100 : PLL_UNUSED;
}

static bool holds(const struct road *r)
{
	u32 w[3];

	road_words(r->mhz, w);
	return rd(MIF_ROW0) == w[0] && rd(MIF_ROW0 + 4) == w[1] &&
		!(rd(MIF_ROW0 + 8) & 0xffff) && rd(MMC_PLL8) == w[2];
}

/* would anybody else notice a change of the PLL's divider? */
static bool mmc_is_free(void)
{
	return mux(MUX_BUSP) != 2 && mux(MUX_BUS) != FROM_MMC &&
		mux(MUX_CCI) != FROM_MMC && mux(MUX_G3D) != FROM_MMC &&
		mux(MUX_HPM) != 4 && mux(MUX_EMMC) != 5 && mux(MUX_AUD_CPU) != 5;
}

static int halve(bool on)
{
	u32 v = readl(cmu + DIV_MMC);

	if ((v & 1) == on)
		return 0;
	if (!mmc_is_free())
		return -EBUSY;
	writel((v & ~1) | on, cmu + DIV_MMC);
	udelay(20);

	return (readl(cmu + DIV_MMC) & 1) == on ? 0 : -EIO;
}

static int put(const struct road *r)
{
	bool fast = r->mhz != STOCK_MHZ;
	u32 w[3];
	int ret = 0;

	if (fast)
		ret = halve(false);
	if (!ret)
		ret = fvmap_write_volt(ACPM_DVFS_INT, INT_KHZ, r->uV);
	if (ret)
		return ret;

	road_words(r->mhz, w);
	wr(MMC_PLL8, w[2]);
	wr(MIF_ROW0, w[0]);
	wr(MIF_ROW0 + 4, w[1]);
	/* reading makes sure that the writes have arrived */
	if (!holds(r))
		return -EIO;
	if (!fast)
		ret = halve(true);
	if (!ret)
		cur = *r;

	return ret;
}

static int set_road(const struct road *r)
{
	int n, slow = 0, ret = -EBUSY;

	/* nobody may use the row while it changes */
	pm_qos_update_request(&qos_max, SAFE_KHZ);
	for (n = 0; n < 100 && slow < 3; n++) {
		msleep(10);
		slow = fvmap_read_pll(ACPM_DVFS_MIF) / 2 <= SAFE_KHZ + 2000 &&
			mux(MUX_CCI) != FROM_MMC && mux(MUX_G3D) != FROM_MMC ?
			slow + 1 : 0;
	}
	if (slow == 3) {
		ret = put(r);
		if (ret && put(&stock)) {
			pr_err("insomniac: the road table doesn't take the stock values, the RAM stays at %d kHz\n",
				SAFE_KHZ);
			return ret;
		}
	}
	pm_qos_update_request(&qos_max, PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE);

	return ret;
}

/* "<MHz> [mV]" or "stock"; kHz and uV work as well */
static int parse_road(const char *buf, struct road *r)
{
	u32 mhz, volt = 0;

	*r = stock;
	if (sysfs_streq(buf, "stock"))
		return 0;
	if (sscanf(buf, "%u %u", &mhz, &volt) < 1)
		return -EINVAL;
	if (mhz > 100000)
		mhz /= 1000;
	if (mhz == STOCK_MHZ)
		return 0;
	if (mhz < MIN_MHZ || mhz > MAX_MHZ)
		return -EINVAL;
	r->mhz = rounddown(mhz, STEP_MHZ);

	if (!volt) {
		r->uV = min_t(u32, road_uV(r->mhz), MAX_UV);
		return 0;
	}
	if (volt < 10000)
		volt *= 1000;
	if (volt > MAX_UV)
		return -EINVAL;
	/* nearest step, so that 787 means 787.5 mV */
	r->uV = rounddown(volt + VOLT_STEP / 2, VOLT_STEP);

	return r->uV < stock.uV ? -EINVAL : 0;
}

static u32 pll_khz(u32 off, s32 k)
{
	u32 v = readl(cmu + off), p = v >> 8 & 0x3f;
	s64 f = (s64)26000 * (((v >> 16 & 0x3ff) << 16) + k);

	return p ? div_s64(f, p << 16) >> (v & 7) : 0;
}

/* what the registers of a road say right now */
static u32 road_khz(u32 m, u32 d)
{
	u32 src = mux(m) & 3, f;

	if (src == FROM_MMC)
		f = pll_khz(PLL_MMC, (s16)readl(cmu + PLL_MMC_K)) /
			((readl(cmu + DIV_MMC) & 1) + 1);
	else
		f = src == 1 ? pll_khz(PLL_SHARED1, 0) / 2 :
			pll_khz(PLL_SHARED0, 0) / (src ? 3 : 2);

	return f / ((readl(cmu + d) & 15) + 1);
}

static ssize_t road_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	ssize_t len;

	mutex_lock(&road_lock);
	len = scnprintf(buf, PAGE_SIZE,
		"top %u MHz %u uV, now cpu %u gpu %u kHz (stock %u MHz %u uV)%s\n",
		cur.mhz, rd(INT_ROW1 + 4), road_khz(MUX_CCI, DIV_CCI),
		road_khz(MUX_G3D, DIV_G3D), stock.mhz, stock.uV,
		holds(&cur) ? "" : " TABLE CHANGED");
	mutex_unlock(&road_lock);

	return len;
}

/************************************************************************
 *			The speed after the boot			*
 ************************************************************************/
static enum { BOOT_WAITS, BOOT_DONE, BOOT_FAILED, BOOT_CRASHED, BOOT_OFF } boot_state;
static const char * const boot_text[] = {
	"waiting", "applied", "failed", "skipped, the last run crashed",
	"not used, road was written",
};
static int boot_tries;

static void boot_fn(struct work_struct *work);
static DECLARE_DELAYED_WORK(boot_work, boot_fn);

static void boot_fn(struct work_struct *work)
{
	int ret = -EBUSY;

	mutex_lock(&road_lock);
	if (boot_state != BOOT_WAITS)
		goto out;
	if (!sleeping)
		ret = set_road(&boot);
	if (ret == -EBUSY && ++boot_tries < 10) {
		schedule_delayed_work(&boot_work, 10 * HZ);
		goto out;
	}
	boot_state = ret ? BOOT_FAILED : BOOT_DONE;
	pr_info("insomniac: roads after the boot: %u MHz %u uV: %d\n",
		boot.mhz, boot.uV, ret);
out:
	mutex_unlock(&road_lock);
}

static ssize_t road_boot_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	ssize_t len;

	mutex_lock(&road_lock);
	len = scnprintf(buf, PAGE_SIZE, "%u MHz %u uV, %d s after the start: %s\n",
		boot.mhz, boot.uV, BOOT_WAIT, boot_text[boot_state]);
	mutex_unlock(&road_lock);

	return len;
}

/* takes the same words as road; a later write is carried out at once */
static ssize_t road_boot_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	struct road r;
	int ret = parse_road(buf, &r);

	if (ret)
		return ret;

	mutex_lock(&road_lock);
	boot = r;
	if (boot_state == BOOT_DONE || boot_state == BOOT_FAILED) {
		boot_state = BOOT_WAITS;
		boot_tries = 0;
		schedule_delayed_work(&boot_work, 0);
	}
	mutex_unlock(&road_lock);

	return count;
}

static ssize_t road_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	struct road r;
	int ret = parse_road(buf, &r);

	if (ret)
		return ret;

	mutex_lock(&road_lock);
	if (boot_state == BOOT_WAITS)
		boot_state = BOOT_OFF;
	ret = sleeping ? -EBUSY : set_road(&r);
	mutex_unlock(&road_lock);
	pr_info("insomniac: roads %u MHz %u uV: %d\n", r.mhz, r.uV, ret);

	return ret ? ret : count;
}

static struct kobj_attribute road_attr = __ATTR_RW(road);
static struct kobj_attribute road_boot_attr = __ATTR_RW(road_boot);

/*
 * Deep sleep resets the clock controller, and the firmware sets it up again
 * for the stock table. So the tablet goes to sleep with that one.
 */
static int road_pm(struct notifier_block *nb, unsigned long event, void *unused)
{
	int ret = NOTIFY_OK;

	mutex_lock(&road_lock);
	if (event == PM_SUSPEND_PREPARE)
		sleeping = true;
	else if (event == PM_POST_SUSPEND)
		sleeping = false;

	if (event == PM_SUSPEND_PREPARE && cur.mhz != STOCK_MHZ) {
		asleep = cur;
		if (set_road(&stock)) {
			asleep.mhz = 0;
			ret = NOTIFY_BAD;
		}
	} else if (event == PM_POST_SUSPEND && asleep.mhz) {
		set_road(&asleep);
		asleep.mhz = 0;
	}
	mutex_unlock(&road_lock);

	return ret;
}

static struct notifier_block road_pm_nb = { .notifier_call = road_pm };

/* is this the table that was analysed? */
static bool road_known(void)
{
	static const u8 cci[10] = { 0, 0, 0, 1, 1, 2, 0, 2, 2, 2 };
	u8 row[2];
	u32 off;
	int i;

	if (rd(FVMAP) != 0x020a0a00 || rd(MMC_PLL0) != PLL_800 ||
	    rd(INT_ROW1) != INT_KHZ || !holds(&stock))
		return false;
	/* no other row may use the PLL's setting 8 or take the CPU's road from it */
	for (i = 1; i < 10; i++) {
		off = MIF_ROW0 + i * 10;
		row[0] = rd((off + 1) & ~3) >> ((off + 1) & 3) * 8;
		row[1] = rd((off + 3) & ~3) >> ((off + 3) & 3) * 8;
		if (row[0] || row[1] != cci[i])
			return false;
	}
	/* 1599 and 1332.5 MHz, both shared by half of the chip */
	return abs((int)pll_khz(PLL_SHARED0, 0) - 1599000) < 9000 &&
		abs((int)pll_khz(PLL_SHARED1, 0) - 1332500) < 9000 &&
		(readl(cmu + DIV_MMC) & 1);
}

int __init insomniac_road_init(struct kobject *kobj)
{
	if (!sram_fvmap_base)
		return -ENODEV;
	sram = sram_fvmap_base - FVMAP;
	cmu = ioremap(CMU_TOP, 0x2000);
	if (!cmu)
		return -ENOMEM;

	stock.uV = rd(INT_ROW1 + 4);
	cur = stock;
	if (!road_known() || stock.uV < 600000 || stock.uV > MAX_UV) {
		pr_err("insomniac: unknown road table (%x %x %x %x, %u uV)\n",
			rd(FVMAP), rd(MIF_ROW0), rd(MIF_ROW0 + 4), rd(MMC_PLL8),
			stock.uV);
		iounmap(cmu);
		return -ENODEV;
	}
	boot.mhz = BOOT_MHZ;
	boot.uV = min_t(u32, road_uV(BOOT_MHZ), MAX_UV);

	pm_qos_add_request(&qos_max, PM_QOS_BUS_THROUGHPUT_MAX,
				PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE);
	register_pm_notifier(&road_pm_nb);

	if (insomniac_last_run_crashed())
		boot_state = BOOT_CRASHED;
	else
		schedule_delayed_work(&boot_work, BOOT_WAIT * HZ);

	return sysfs_create_file(kobj, &road_attr.attr) ?:
		sysfs_create_file(kobj, &road_boot_attr.attr);
}
