// SPDX-License-Identifier: GPL-2.0
/*
 * Insomniac kernel for the Galaxy Tab S6 Lite (Exynos 9611)
 *
 *  - volt_table files for hKtweaks: they change the frequency/voltage table
 *    that the power firmware (ACPM) uses
 *  - HeatGuard: at the limit (100 C) the CPU and the GPU lose one speed step
 *    at a time, and get it back when they have cooled down
 *  - /sys/kernel/insomniac/clocks: real clocks, counted by the hardware
 */

#include <linux/cpu.h>
#include <linux/cpufreq.h>
#include <linux/device.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/ktime.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/sysfs.h>
#include <linux/thermal.h>
#include <linux/workqueue.h>
#include <dt-bindings/clock/exynos9610.h>
#include <soc/samsung/cal-if.h>
#include <soc/samsung/insomniac.h>

#include "cal-if/fvmap.h"

#define INSOMNIAC_VERSION	"1.1.0"

static struct kobject *insomniac_kobj;

/************************************************************************
 *				Voltages				*
 ************************************************************************/
#define VOLT_STEP		6250		/* step of the PMIC's bucks */
#define VOLT_LEVELS		32
#define VOLT_MAX_DROP		200000		/* below the stock voltage */

struct volt_domain {
	const char *name;
	unsigned int cal_id;
	unsigned int max_uV;
	unsigned int min_uV;
	int margin;
	int levels;
	struct dvfs_rate_volt stock[VOLT_LEVELS];
};

/* the upper limits are below what the regulators are allowed to supply */
static struct volt_domain volt_domains[] = {
	{ "cpu_little",	ACPM_DVFS_CPUCL0,	1300000, 500000 },
	{ "cpu_big",	ACPM_DVFS_CPUCL1,	1262500, 500000 },
	{ "gpu",	ACPM_DVFS_G3D,		1100000, 500000 },
	{ "mif",	ACPM_DVFS_MIF,		 850000, 500000 },
};

static DEFINE_MUTEX(volt_lock);

static struct volt_domain *find_volt_domain(unsigned int cal_id)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(volt_domains); i++)
		if (volt_domains[i].cal_id == cal_id)
			return &volt_domains[i];

	return NULL;
}

static void volt_save_stock(struct volt_domain *vd)
{
	if (!vd->levels)
		vd->levels = max(0, fvmap_read_rows(vd->cal_id, vd->stock,
							VOLT_LEVELS));
}

/* one "<kHz> <uV>" line per speed, fastest first: the format of hKtweaks */
ssize_t insomniac_volt_show(unsigned int cal_id, char *buf)
{
	struct volt_domain *vd = find_volt_domain(cal_id);
	struct dvfs_rate_volt rows[VOLT_LEVELS];
	unsigned long min = cal_dfs_get_min_freq(cal_id);
	ssize_t len = 0;
	int i, levels;

	if (!vd)
		return -ENODEV;

	mutex_lock(&volt_lock);
	volt_save_stock(vd);
	levels = fvmap_read_rows(cal_id, rows, VOLT_LEVELS);
	mutex_unlock(&volt_lock);

	for (i = 0; i < levels; i++)
		if (rows[i].rate >= min)
			len += scnprintf(buf + len, PAGE_SIZE - len, "%lu %u\n",
					rows[i].rate, rows[i].volt);

	return levels < 0 ? levels : len;
}

/* "<kHz> <uV>" sets one speed, "stock" brings all voltages back */
ssize_t insomniac_volt_store(unsigned int cal_id, const char *buf, size_t count)
{
	struct volt_domain *vd = find_volt_domain(cal_id);
	unsigned int khz, uV, low;
	int i, ret = 0;

	if (!vd)
		return -ENODEV;

	mutex_lock(&volt_lock);
	volt_save_stock(vd);

	if (sysfs_streq(buf, "stock")) {
		for (i = 0; i < vd->levels && !ret; i++)
			ret = fvmap_write_volt(cal_id, vd->stock[i].rate,
						vd->stock[i].volt);
		goto out;
	}

	ret = -EINVAL;
	if (sscanf(buf, "%u %u", &khz, &uV) != 2)
		goto out;

	for (i = 0; i < vd->levels; i++)
		if (vd->stock[i].rate == khz)
			break;
	if (i == vd->levels)
		goto out;

	uV = rounddown(uV, VOLT_STEP);
	low = max(vd->min_uV, vd->stock[i].volt - VOLT_MAX_DROP);
	if (uV < low || uV > max(vd->max_uV, vd->stock[i].volt)) {
		pr_warn("insomniac: %s %u kHz: %u uV refused (%u to %u)\n",
			vd->name, khz, uV, low, vd->max_uV);
		goto out;
	}

	ret = fvmap_write_volt(cal_id, khz, uV);
	pr_info("insomniac: %s %u kHz: %u uV (stock %u), ret %d\n",
		vd->name, khz, uV, vd->stock[i].volt, ret);
out:
	mutex_unlock(&volt_lock);

	return ret ? ret : count;
}

static ssize_t cluster0_volt_table_show(struct kobject *kobj,
				struct kobj_attribute *attr, char *buf)
{
	return insomniac_volt_show(ACPM_DVFS_CPUCL0, buf);
}

static ssize_t cluster0_volt_table_store(struct kobject *kobj,
		struct kobj_attribute *attr, const char *buf, size_t count)
{
	return insomniac_volt_store(ACPM_DVFS_CPUCL0, buf, count);
}

static ssize_t cluster1_volt_table_show(struct kobject *kobj,
				struct kobj_attribute *attr, char *buf)
{
	return insomniac_volt_show(ACPM_DVFS_CPUCL1, buf);
}

static ssize_t cluster1_volt_table_store(struct kobject *kobj,
		struct kobj_attribute *attr, const char *buf, size_t count)
{
	return insomniac_volt_store(ACPM_DVFS_CPUCL1, buf, count);
}

static struct kobj_attribute cluster0_volt_attr = __ATTR_RW(cluster0_volt_table);
static struct kobj_attribute cluster1_volt_attr = __ATTR_RW(cluster1_volt_table);

static struct attribute *mp_cpufreq_attrs[] = {
	&cluster0_volt_attr.attr,
	&cluster1_volt_attr.attr,
	NULL,
};

static const struct attribute_group mp_cpufreq_group = {
	.attrs = mp_cpufreq_attrs,
};

/* the RAM's file sits next to the other files of its devfreq device */
static ssize_t volt_table_show(struct device *dev,
				struct device_attribute *attr, char *buf)
{
	return insomniac_volt_show(ACPM_DVFS_MIF, buf);
}

static ssize_t volt_table_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t count)
{
	return insomniac_volt_store(ACPM_DVFS_MIF, buf, count);
}

static DEVICE_ATTR_RW(volt_table);

int insomniac_volt_file(struct device *dev)
{
	return device_create_file(dev, &dev_attr_volt_table);
}

/*
 * Second way to change voltages: a request to the power firmware that shifts
 * all speeds of one domain. "<name> <uV>", for example "cpu_big -25000".
 */
static ssize_t margin_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	ssize_t len = 0;
	int i;

	for (i = 0; i < ARRAY_SIZE(volt_domains); i++)
		len += scnprintf(buf + len, PAGE_SIZE - len, "%s %d\n",
				volt_domains[i].name, volt_domains[i].margin);

	return len;
}

static ssize_t margin_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	char name[16];
	int i, uV;

	if (sscanf(buf, "%15s %d", name, &uV) != 2)
		return -EINVAL;
	if (uV < -100000 || uV > 50000 || uV % VOLT_STEP)
		return -EINVAL;

	for (i = 0; i < ARRAY_SIZE(volt_domains); i++) {
		if (strcmp(name, volt_domains[i].name))
			continue;
		mutex_lock(&volt_lock);
		cal_dfs_set_volt_margin(volt_domains[i].cal_id, uV);
		volt_domains[i].margin = uV;
		mutex_unlock(&volt_lock);
		return count;
	}

	return -EINVAL;
}

/************************************************************************
 *				HeatGuard				*
 ************************************************************************/
#define HEAT_LIMIT		100		/* C */
#define HEAT_LIMIT_MIN		60
#define HEAT_LIMIT_MAX		103		/* Samsung's limits start at 104 */
#define HEAT_RELEASE		3		/* C below the limit */
#define HEAT_HISTORY		8
#define HEAT_AHEAD		150		/* ms to look ahead */

struct heat_unit {
	const char *zone;
	int cpu;				/* first CPU, -1: GPU */
	unsigned int floor;			/* never slower than this, kHz */
	struct thermal_zone_device *tz;
	int temp;				/* C */
	int max_temp;
	unsigned int cap;			/* kHz, 0: no limit */
	unsigned int recent[HEAT_HISTORY];	/* speeds, temperatures and */
	int before[HEAT_HISTORY];		/* times of the last checks */
	ktime_t when[HEAT_HISTORY];
	unsigned int steps;			/* steps taken down so far */
	ktime_t changed;
};

static struct heat_unit heat_units[] = {
	{ .zone = "BIG",	.cpu = 4,	.floor = 1456000 },
	{ .zone = "LITTLE",	.cpu = 0,	.floor = 1118000 },
	{ .zone = "G3D",	.cpu = -1,	.floor = 455000 },
};

static int heat_limit = HEAT_LIMIT;
static unsigned int heat_tick;
static bool heat_ready;
static struct workqueue_struct *heat_wq;
static void heat_work_fn(struct work_struct *work);
static DECLARE_DELAYED_WORK(heat_work, heat_work_fn);

/* next speed below (dir < 0) or above (dir > 0) khz, 0 if there is none */
static unsigned int heat_next_cpu(struct cpufreq_policy *policy,
					unsigned int khz, int dir)
{
	struct cpufreq_frequency_table *pos;
	unsigned int best = 0;

	cpufreq_for_each_valid_entry(pos, policy->freq_table) {
		if (dir < 0 && pos->frequency < khz)
			best = max(best, pos->frequency);
		if (dir > 0 && pos->frequency > khz)
			best = best ? min(best, pos->frequency) : pos->frequency;
	}

	return best;
}

static unsigned int heat_next_gpu(unsigned int khz, int dir)
{
	unsigned int best = 0, clock;
	int i;

	for (i = 0; i < insomniac_gpu_levels(); i++) {
		clock = insomniac_gpu_clock(i);
		if (!clock)
			continue;
		if (dir < 0 && clock < khz)
			best = max(best, clock);
		if (dir > 0 && clock > khz)
			best = best ? min(best, clock) : clock;
	}

	return best;
}

static void heat_step(struct heat_unit *u, int dir, int steps)
{
	struct cpufreq_policy *policy = NULL;
	unsigned int from = 0, next, user_max;
	int i;

	if (u->cpu >= 0) {
		policy = cpufreq_cpu_get(u->cpu);
		if (!policy)
			return;
		user_max = policy->user_policy.max;
	} else {
		user_max = insomniac_gpu_clock(0);
	}

	/* the first step down starts at the speed that made the heat */
	from = u->cap;
	if (!from) {
		for (i = 0; i < HEAT_HISTORY; i++)
			from = max(from, u->recent[i]);
		if (from <= u->floor)
			goto out;
	}

	for (i = 0; i < steps; i++) {
		next = policy ? heat_next_cpu(policy, from, dir) :
				heat_next_gpu(from, dir);
		if (dir < 0 && next < u->floor)
			break;
		from = next;
		if (!next)
			break;
	}

	/* back at the speed that the user allows: no limit any more */
	if (dir > 0 && (!from || from >= user_max))
		from = 0;

	if (from == u->cap)
		goto out;

	if (dir < 0)
		u->steps++;
	u->cap = from;
	u->changed = ktime_get();
	if (policy)
		cpufreq_update_policy(u->cpu);
	else
		insomniac_gpu_cap(from);
out:
	if (policy)
		cpufreq_cpu_put(policy);
}

/*
 * The temperature that is coming: goes on rising as it did over the last
 * 80 ms or more. The big cores can gain 20 C in a fraction of a second, so
 * acting on the present temperature alone shoots past the limit.
 */
static int heat_ahead(struct heat_unit *u, int temp, ktime_t now)
{
	int i, slot;
	s64 ms;

	for (i = 1; i < HEAT_HISTORY; i++) {
		slot = (heat_tick - i) % HEAT_HISTORY;
		ms = ktime_ms_delta(now, u->when[slot]);
		if (ms < 80)
			continue;
		if (ms > 2000 || temp <= u->before[slot])
			break;
		return temp + min_t(int, 20, (temp - u->before[slot]) *
					HEAT_AHEAD / (int)ms);
	}

	return temp;
}

static void heat_check(struct heat_unit *u)
{
	struct cpufreq_policy *policy;
	unsigned int cur = 0;
	int temp, ahead, limit = READ_ONCE(heat_limit);
	ktime_t now;
	s64 since;

	if (IS_ERR_OR_NULL(u->tz)) {
		u->tz = thermal_zone_get_zone_by_name(u->zone);
		if (IS_ERR(u->tz))
			return;
	}
	if (thermal_zone_get_temp(u->tz, &temp))
		return;

	u->temp = temp / 1000;
	u->max_temp = max(u->max_temp, u->temp);

	now = ktime_get();
	temp = u->temp;
	/* only near the limit: a short peak far below it is nobody's business */
	ahead = temp >= limit - 12 ? heat_ahead(u, temp, now) : temp;
	u->before[heat_tick % HEAT_HISTORY] = temp;
	u->when[heat_tick % HEAT_HISTORY] = now;

	if (u->cpu >= 0) {
		policy = cpufreq_cpu_get(u->cpu);
		if (policy) {
			cur = policy->cur;
			cpufreq_cpu_put(policy);
		}
	} else {
		cur = insomniac_gpu_cur();
	}
	u->recent[heat_tick % HEAT_HISTORY] = cur;

	since = ktime_ms_delta(now, u->changed);

	/* one step for every 3 C that it is, or will be, too hot */
	if (ahead >= limit && (since >= 80 || temp >= limit + 2))
		heat_step(u, -1, min(4, 1 + (ahead - limit) / 3));
	else if (u->cap && ahead <= limit - HEAT_RELEASE && since >= 500)
		heat_step(u, 1, 1);
}

static void heat_work_fn(struct work_struct *work)
{
	int i, delay, hot = 0;

	heat_tick++;
	for (i = 0; i < ARRAY_SIZE(heat_units); i++) {
		heat_check(&heat_units[i]);
		hot = max(hot, heat_units[i].temp + HEAT_LIMIT - heat_limit);
	}

	if (hot >= 80)
		delay = 20;
	else if (hot >= 60)
		delay = 40;
	else if (hot >= 50)
		delay = 200;
	else
		delay = 1000;

	queue_delayed_work(heat_wq, &heat_work, msecs_to_jiffies(delay));
}

/* the sensors' interrupts call this, so a sudden peak isn't missed */
void insomniac_heat_kick(void)
{
	if (READ_ONCE(heat_ready))
		mod_delayed_work(heat_wq, &heat_work, 0);
}

static int heat_policy_notifier(struct notifier_block *nb,
				unsigned long event, void *data)
{
	struct cpufreq_policy *policy = data;
	int i;

	if (event != CPUFREQ_ADJUST)
		return NOTIFY_OK;

	for (i = 0; i < ARRAY_SIZE(heat_units); i++) {
		struct heat_unit *u = &heat_units[i];
		unsigned int cap = READ_ONCE(u->cap);

		if (u->cpu >= 0 && cap && cpumask_test_cpu(u->cpu, policy->related_cpus))
			cpufreq_verify_within_limits(policy, 0, cap);
	}

	return NOTIFY_OK;
}

static struct notifier_block heat_policy_nb = {
	.notifier_call = heat_policy_notifier,
};

static ssize_t heat_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	ssize_t len = 0;
	int i;

	for (i = 0; i < ARRAY_SIZE(heat_units); i++) {
		struct heat_unit *u = &heat_units[i];

		len += scnprintf(buf + len, PAGE_SIZE - len,
			"%s now %d C, highest %d C, HeatGuard limit %u kHz, steps down %u\n",
			u->zone, u->temp, u->max_temp, u->cap, u->steps);
	}

	return len;
}

/* writing anything starts a new measurement */
static ssize_t heat_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	int i;

	for (i = 0; i < ARRAY_SIZE(heat_units); i++) {
		heat_units[i].max_temp = 0;
		heat_units[i].steps = 0;
	}

	return count;
}

static ssize_t heat_limit_show(struct kobject *kobj,
				struct kobj_attribute *attr, char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", heat_limit);
}

static ssize_t heat_limit_store(struct kobject *kobj,
		struct kobj_attribute *attr, const char *buf, size_t count)
{
	int val, ret;

	ret = kstrtoint(buf, 0, &val);
	if (ret)
		return ret;
	if (val < HEAT_LIMIT_MIN || val > HEAT_LIMIT_MAX)
		return -EINVAL;

	WRITE_ONCE(heat_limit, val);
	insomniac_heat_kick();

	return count;
}

/************************************************************************
 *				Real clocks				*
 ************************************************************************/
struct cpu_measure {
	unsigned int khz;
	unsigned int set;
};

#define ADD_8	"add x9, x9, #1\n add x9, x9, #1\n add x9, x9, #1\n" \
		"add x9, x9, #1\n add x9, x9, #1\n add x9, x9, #1\n" \
		"add x9, x9, #1\n add x9, x9, #1\n"
#define ADD_64	ADD_8 ADD_8 ADD_8 ADD_8 ADD_8 ADD_8 ADD_8 ADD_8
#define ADD_256	ADD_64 ADD_64 ADD_64 ADD_64

/* 1024 cycles per turn: every addition has to wait for the one before it */
static noinline void cycle_chain(unsigned long turns)
{
	asm volatile("1:\n" ADD_256 ADD_256 ADD_256 ADD_256
		"subs %0, %0, #1\n b.ne 1b\n"
		: "+r" (turns) : : "x9", "cc");
}

/*
 * The perf counters are refused to kernel threads by SELinux, so time a known
 * number of cycles instead. Interruptions only make a slice slower: the
 * fastest one counts.
 */
static long measure_cpu(void *arg)
{
	struct cpu_measure *m = arg;
	ktime_t t0, end;
	s64 ns;
	int i;

	end = ktime_add_ms(ktime_get(), 60);	/* speeds the core up */
	while (ktime_before(ktime_get(), end))
		cycle_chain(200);

	for (i = 0; i < 12; i++) {
		t0 = ktime_get();
		cycle_chain(4000);
		ns = ktime_to_ns(ktime_sub(ktime_get(), t0));
		m->khz = max_t(unsigned int, m->khz,
				div64_u64(4000ULL * 1024 * 1000000, ns));
	}
	m->set = cpufreq_quick_get(smp_processor_id());

	return 0;
}

static ssize_t clocks_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	static const struct { const char *name; int cpu; } cpus[] = {
		{ "cpu_little", 0 }, { "cpu_big", 4 },
	};
	unsigned int set, pll, real;
	ssize_t len = 0;
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(cpus); i++) {
		struct cpu_measure m = { 0 };

		ret = work_on_cpu_safe(cpus[i].cpu, measure_cpu, &m);
		if (ret)
			len += scnprintf(buf + len, PAGE_SIZE - len,
					"%s error %d\n", cpus[i].name, ret);
		else
			len += scnprintf(buf + len, PAGE_SIZE - len,
					"%s set %u real %u kHz\n",
					cpus[i].name, m.set, m.khz);
	}

	ret = insomniac_gpu_measure(&set, &pll, &real);
	if (ret)
		len += scnprintf(buf + len, PAGE_SIZE - len, "gpu error %d\n", ret);
	else
		len += scnprintf(buf + len, PAGE_SIZE - len,
				"gpu set %u pll %u real %u kHz\n", set, pll, real);

	len += scnprintf(buf + len, PAGE_SIZE - len, "mif set %lu pll %u kHz\n",
			cal_dfs_cached_get_rate(ACPM_DVFS_MIF),
			fvmap_read_pll(ACPM_DVFS_MIF) / 2);	/* the RAM halves it */

	return len;
}

/************************************************************************
 *				GPU top speed				*
 ************************************************************************/
static ssize_t gpu_top_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "%d\n", insomniac_gpu_clock(0));
}

/* "<kHz> <uV>" replaces the GPU's fastest speed until the next reboot */
static ssize_t gpu_top_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	struct volt_domain *vd = find_volt_domain(ACPM_DVFS_G3D);
	unsigned int khz, uV;
	int ret;

	if (sscanf(buf, "%u %u", &khz, &uV) != 2)
		return -EINVAL;

	uV = rounddown(uV, VOLT_STEP);
	/* the PLL can't go above 1200 MHz */
	if (khz < 1000000 || khz > 1200000 || uV < 850000 || uV > vd->max_uV)
		return -EINVAL;

	mutex_lock(&volt_lock);
	volt_save_stock(vd);
	ret = insomniac_gpu_replace_top(khz, uV);
	if (!ret) {
		vd->stock[0].rate = insomniac_gpu_clock(0);
		vd->stock[0].volt = uV;
	}
	mutex_unlock(&volt_lock);

	return ret ? ret : count;
}

/************************************************************************/

static ssize_t version_show(struct kobject *kobj, struct kobj_attribute *attr,
				char *buf)
{
	return scnprintf(buf, PAGE_SIZE, "Insomniac P610 %s\n", INSOMNIAC_VERSION);
}

static ssize_t fvmap_read(struct file *file, struct kobject *kobj,
			struct bin_attribute *attr, char *buf, loff_t off,
			size_t count)
{
	return fvmap_dump(buf, off, count);
}

static struct kobj_attribute version_attr = __ATTR_RO(version);
static struct kobj_attribute heat_attr = __ATTR_RW(heat);
static struct kobj_attribute heat_limit_attr = __ATTR_RW(heat_limit);
static struct kobj_attribute clocks_attr = __ATTR(clocks, 0400, clocks_show, NULL);
static struct kobj_attribute margin_attr = __ATTR_RW(margin);
static struct kobj_attribute gpu_top_attr = __ATTR_RW(gpu_top);

static struct attribute *insomniac_attrs[] = {
	&version_attr.attr,
	&heat_attr.attr,
	&heat_limit_attr.attr,
	&clocks_attr.attr,
	&margin_attr.attr,
	&gpu_top_attr.attr,
	NULL,
};

static struct bin_attribute fvmap_attr = {
	.attr = { .name = "fvmap", .mode = 0400 },
	.read = fvmap_read,
};

static struct bin_attribute *insomniac_bin_attrs[] = {
	&fvmap_attr,
	NULL,
};

static const struct attribute_group insomniac_group = {
	.attrs = insomniac_attrs,
	.bin_attrs = insomniac_bin_attrs,
};

static int __init insomniac_init(void)
{
	struct kobject *mp;
	int i, ret;

	mutex_lock(&volt_lock);
	for (i = 0; i < ARRAY_SIZE(volt_domains); i++)
		volt_save_stock(&volt_domains[i]);
	mutex_unlock(&volt_lock);

	insomniac_kobj = kobject_create_and_add("insomniac", kernel_kobj);
	if (!insomniac_kobj)
		return -ENOMEM;
	ret = sysfs_create_group(insomniac_kobj, &insomniac_group);
	if (ret)
		pr_err("insomniac: no control files (%d)\n", ret);
	ret = insomniac_ram_init(insomniac_kobj);
	if (ret)
		pr_err("insomniac: no RAM control (%d)\n", ret);
	ret = insomniac_road_init(insomniac_kobj);
	if (ret)
		pr_err("insomniac: no road control (%d)\n", ret);

	mp = kobject_create_and_add("mp-cpufreq", cpufreq_global_kobject);
	if (!mp || sysfs_create_group(mp, &mp_cpufreq_group))
		pr_err("insomniac: no CPU voltage files\n");

	heat_wq = alloc_workqueue("heatguard",
				WQ_UNBOUND | WQ_HIGHPRI | WQ_FREEZABLE, 1);
	if (!heat_wq)
		return -ENOMEM;

	cpufreq_register_notifier(&heat_policy_nb, CPUFREQ_POLICY_NOTIFIER);
	WRITE_ONCE(heat_ready, true);
	queue_delayed_work(heat_wq, &heat_work, HZ);

	pr_info("insomniac: " INSOMNIAC_VERSION ", HeatGuard at %d C\n", heat_limit);

	return 0;
}
late_initcall_sync(insomniac_init);
