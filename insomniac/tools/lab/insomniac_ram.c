// SPDX-License-Identifier: GPL-2.0
/*
 * Insomniac P610 lab module 3b: a faster top speed for the RAM, and the parts
 * of the change one by one.
 *
 * The power firmware (ACPM) looks up the PLL setting, the voltage and the
 * controller timings of a RAM speed in its SRAM on every switch. This module
 * replaces them for the fastest speed only, while the RAM runs at a slower
 * one. The kernel goes on calling that speed 2093 MHz. A restart brings
 * everything back, because the bootloader loads the firmware again.
 *
 *   echo "2132000 775000" > /proc/insomniac_ram	kHz, uV [, read latency +0..4]
 *   echo "raw 484 775000 2093000 2097" > /proc/insomniac_ram
 *	PLL multiplier (483 = stock, 4.33 MHz each), uV, timings for kHz, MHz for the PHY
 *   echo stock > /proc/insomniac_ram
 *   cat /proc/insomniac_ram
 */
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/kallsyms.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/pm_qos.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/suspend.h>
#include <linux/uaccess.h>
#include <dt-bindings/clock/exynos9610.h>

#include "ram_timing.h"

/* offsets in the firmware's SRAM */
#define FVMAP		0x12400
#define DIRECTORY	0x130f0
#define TOP_PLL		0x1250c		/* PLL_MIF setting of level 0 */
#define TOP_RATE	0x125cc
#define TOP_VOLT	0x125d0
#define TOP_TIMING	0x131a0
#define TOP_PHY		0x13548

#define STOCK_KHZ	2093000
#define STOCK_PLL	0x01e30300	/* M << 16 | P << 8 | S, 26 MHz * M / P / 2 */
#define SAFE_KHZ	1539000		/* the RAM waits here during a change */
#define MAX_KHZ		2250000		/* the PLL ends at 4500 MHz */
#define MAX_UV		850000

static void __iomem *sram;
static unsigned int (*read_pll)(unsigned int id);
static int (*write_volt)(unsigned int id, unsigned int rate, unsigned int uV);

static DEFINE_MUTEX(lock);
static struct pm_qos_request qos_max;
/* what the top speed is made of */
struct ram_top {
	u32 pll;	/* multiplier M */
	u32 khz;	/* speed that the timings are for */
	u32 lat;
	u32 phy;	/* MHz that the PHY is told */
};

static const struct ram_top stock = { 483, STOCK_KHZ, 0, STOCK_KHZ / 1000 };
static struct ram_top cur = { 483, STOCK_KHZ, 0, STOCK_KHZ / 1000 };
static struct ram_top asleep;
static u32 stock_uV, sleep_uV;

static u32 rd(u32 off) { return __raw_readl(sram + off); }
static void wr(u32 off, u32 v) { __raw_writel(v, sram + off); }

static bool is_stock(const struct ram_top *t)
{
	return !memcmp(t, &stock, sizeof(*t));
}

/* does the SRAM hold exactly this? */
static bool holds(const struct ram_top *t)
{
	u32 w[RAM_WORDS];
	int i;

	ram_timing(t->khz, t->lat, w);
	for (i = 0; i < RAM_WORDS; i++)
		if (rd(TOP_TIMING + i * 4) != w[i])
			return false;

	return rd(TOP_PLL) == (t->pll << 16 | 0x300) &&
		rd(TOP_PHY) == ram_phy_word(t->phy * 1000) &&
		rd(TOP_RATE) == STOCK_KHZ;
}

static void put(const struct ram_top *t)
{
	u32 w[RAM_WORDS];
	int i;

	ram_timing(t->khz, t->lat, w);
	for (i = 0; i < RAM_WORDS; i++)
		wr(TOP_TIMING + i * 4, w[i]);
	wr(TOP_PHY, ram_phy_word(t->phy * 1000));
	wr(TOP_PLL, t->pll << 16 | 0x300);
	/* a read makes sure that the writes have arrived */
	rd(TOP_PLL);
}

static int set_speed(const struct ram_top *t, u32 uV)
{
	int n, slow = 0, ret;

	/* the PLL runs at twice the RAM's clock */
	pm_qos_update_request(&qos_max, SAFE_KHZ);
	for (n = 0; n < 100 && slow < 3; n++) {
		msleep(10);
		slow = read_pll(ACPM_DVFS_MIF) <= 2 * SAFE_KHZ + 4000 ? slow + 1 : 0;
	}
	if (slow < 3) {
		ret = -EBUSY;
		goto out;
	}

	ret = write_volt(ACPM_DVFS_MIF, STOCK_KHZ, uV);
	if (!ret) {
		put(t);
		cur = *t;
		if (!holds(t))
			ret = -EIO;
	}
	if (ret) {
		put(&stock);
		write_volt(ACPM_DVFS_MIF, STOCK_KHZ, stock_uV);
		cur = stock;
		/* nothing may run at the top speed if even that failed */
		if (!holds(&stock)) {
			pr_err("insomniac_ram: the SRAM doesn't take the stock values\n");
			return ret;
		}
	}
out:
	pm_qos_update_request(&qos_max, PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE);
	return ret;
}

static ssize_t ram_write(struct file *f, const char __user *ubuf, size_t n, loff_t *pos)
{
	struct ram_top t = stock;
	char buf[48];
	u32 khz, uV;
	int ret;

	if (n >= sizeof(buf))
		return -EINVAL;
	if (copy_from_user(buf, ubuf, n))
		return -EFAULT;
	buf[n] = 0;

	if (!strncmp(buf, "stock", 5)) {
		uV = stock_uV;
	} else if (!strncmp(buf, "raw", 3)) {
		if (sscanf(buf + 3, "%u %u %u %u", &t.pll, &uV, &t.khz, &t.phy) != 4)
			return -EINVAL;
	} else {
		if (sscanf(buf, "%u %u %u", &khz, &uV, &t.lat) < 2)
			return -EINVAL;
		t.pll = (khz * 3 + 6500) / 13000;	/* the nearest one */
		t.khz = t.pll * 13000 / 3;
		t.phy = t.khz / 1000;
	}
	/* 450 = 1950 MHz, 519 = 2249 MHz */
	if (t.pll < 450 || t.pll * 13000 / 3 > MAX_KHZ || t.lat > 4 ||
	    t.khz < STOCK_KHZ || t.khz > MAX_KHZ || t.phy < 1950 || t.phy > 2250 ||
	    uV < stock_uV || uV > MAX_UV || uV % 6250)
		return -EINVAL;

	mutex_lock(&lock);
	ret = set_speed(&t, uV);
	mutex_unlock(&lock);
	pr_info("insomniac_ram: pll %u timings %u +%u phy %u, %u uV: %d\n",
		t.pll, t.khz, t.lat, t.phy, uV, ret);

	return ret ? ret : n;
}

static int ram_show(struct seq_file *s, void *unused)
{
	mutex_lock(&lock);
	seq_printf(s, "top %u kHz %u uV timings %u +%u phy %u | runs now at %u kHz | table %s\n",
		cur.pll * 13000 / 3, rd(TOP_VOLT), cur.khz, cur.lat, cur.phy,
		read_pll(ACPM_DVFS_MIF) / 2, holds(&cur) ? "ok" : "CHANGED");
	mutex_unlock(&lock);

	return 0;
}

static int ram_open(struct inode *i, struct file *f)
{
	return single_open(f, ram_show, NULL);
}

static const struct file_operations ram_fops = {
	.owner = THIS_MODULE, .open = ram_open, .read = seq_read,
	.write = ram_write, .llseek = seq_lseek, .release = single_release,
};

/*
 * After deep sleep the firmware starts the RAM anew and takes the values of
 * the fastest speed as the reference for its saved training. So the tablet
 * always goes to sleep with the stock ones.
 */
static int ram_pm(struct notifier_block *nb, unsigned long event, void *unused)
{
	mutex_lock(&lock);
	if (event == PM_SUSPEND_PREPARE && !is_stock(&cur)) {
		asleep = cur;
		sleep_uV = rd(TOP_VOLT);
		if (set_speed(&stock, stock_uV)) {
			asleep.pll = 0;
			mutex_unlock(&lock);
			return NOTIFY_BAD;
		}
	} else if (event == PM_POST_SUSPEND && asleep.pll) {
		set_speed(&asleep, sleep_uV);
		asleep.pll = 0;
	}
	mutex_unlock(&lock);

	return NOTIFY_OK;
}

static struct notifier_block ram_pm_nb = { .notifier_call = ram_pm };

static int __init ram_init(void)
{
	void __iomem **psram = (void *)kallsyms_lookup_name("acpm_srambase");
	void __iomem **pfv = (void *)kallsyms_lookup_name("sram_fvmap_base");

	read_pll = (void *)kallsyms_lookup_name("fvmap_read_pll");
	write_volt = (void *)kallsyms_lookup_name("fvmap_write_volt");
	if (!psram || !pfv || !read_pll || !write_volt)
		return -ENXIO;
	sram = *psram;
	if ((unsigned long)sram < VMALLOC_START || (unsigned long)sram >= VMALLOC_END ||
	    *pfv != sram + FVMAP)
		return -ENXIO;

	/* the timings must be where, and what, they were in the analysed copy */
	stock_uV = rd(TOP_VOLT);
	if (rd(DIRECTORY) != 0xac2 || rd(DIRECTORY + 4) != TOP_TIMING - 0x13000 ||
	    rd(DIRECTORY + 8) != RAM_WORDS || rd(DIRECTORY + 12) != 11 ||
	    !holds(&stock) || stock_uV < 600000 || stock_uV > MAX_UV) {
		pr_err("insomniac_ram: unknown table (pll %x rate %u volt %u timing %x phy %x)\n",
			rd(TOP_PLL), rd(TOP_RATE), stock_uV, rd(TOP_TIMING), rd(TOP_PHY));
		return -ENODEV;
	}

	if (!proc_create("insomniac_ram", 0600, NULL, &ram_fops))
		return -ENOMEM;
	pm_qos_add_request(&qos_max, PM_QOS_BUS_THROUGHPUT_MAX,
				PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE);
	register_pm_notifier(&ram_pm_nb);

	return 0;
}

static void __exit ram_exit(void)
{
	remove_proc_entry("insomniac_ram", NULL);
	unregister_pm_notifier(&ram_pm_nb);
	mutex_lock(&lock);
	if (!is_stock(&cur))
		set_speed(&stock, stock_uV);
	mutex_unlock(&lock);
	pm_qos_remove_request(&qos_max);
}

module_init(ram_init);
module_exit(ram_exit);
MODULE_LICENSE("GPL");
