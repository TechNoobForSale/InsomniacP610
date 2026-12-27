/* just enough of the kernel for the CPU driver's way into a restart */
#include <errno.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define ARRAY_SIZE(a)		((int)(sizeof(a) / sizeof((a)[0])))
#define pr_err(...)		((void)0)
#define pr_warn(...)		((void)0)
#define pr_debug(...)		((void)0)
#define pr_err_ratelimited(...)	((void)0)
#define min(a, b)		((a) < (b) ? (a) : (b))
#define max(a, b)		((a) > (b) ? (a) : (b))
#define ROWS			6
#define CPUFREQ_TABLE_END	~1u

enum { CPUFREQ_RELATION_L, CPUFREQ_RELATION_H };
enum { SYSTEM_RUNNING, SYSTEM_RESTART };
enum { QOS_MIN, QOS_MAX };

typedef unsigned int u32;
struct cpumask { int x; };
struct rw_semaphore { int x; };
struct mutex { int x; };
struct list_head { struct list_head *next; };
struct pm_qos_request { int class; };
struct cpufreq_governor { char name[16]; };
struct cpufreq_frequency_table { unsigned int driver_data, frequency; };
struct cpufreq_policy {
	struct cpufreq_governor *governor;
	struct cpufreq_frequency_table *freq_table;
	unsigned int cpu, cur, min, max;
	struct rw_semaphore rwsem;
};
struct exynos_cpufreq_domain {
	int id, dm_type, pm_qos_min_class, pm_qos_max_class;
	bool enabled;
	struct cpumask cpus;
	struct mutex lock;
	struct list_head dm_list;
	struct cpufreq_frequency_table *freq_table;
	struct pm_qos_request min_qos_req, max_qos_req;
	unsigned int old, min_freq, max_freq, resume_freq, held_freq;
};

static struct cpumask cpu_mask, *cpu_online_mask = &cpu_mask;
static struct list_head elsewhere;
static struct cpufreq_frequency_table freq_table[ROWS + 1];
static struct cpufreq_policy cpu_policy;
static struct exynos_cpufreq_domain dom;
static unsigned int real_clock, dm_clock;
static int system_state, qos[2], locks;
static jmp_buf stuck;

/* a loop that never ends takes the lock again and again */
static void mutex_lock(struct mutex *m)
{
	if (++locks > 1000)
		longjmp(stuck, 1);
}
#define mutex_unlock(m)			((void)0)
#define down_read(s)			((void)0)
#define up_read(s)			((void)0)
#define down_write(s)			((void)0)
#define up_write(s)			((void)0)
#define cpumask_and(d, a, b)		((void)(d))
#define cpumask_empty(m)		0
#define cpumask_first(m)		0
#define cpufreq_cpu_get(c)		(&cpu_policy)
#define cpufreq_cpu_put(p)		((void)0)
#define find_domain(c)			(&dom)
#define get_freq(d)			real_clock
#define list_empty(l)			((l)->next == (l))
#define pm_qos_request(c)		qos[c]
#define pm_qos_update_request(r, v)	(qos[(r)->class] = (v))
#define arch_set_freq_scale(a, b, c)	((void)0)
#define __disable_domain(d)		((d)->enabled = false)
#define enable_domain(d)		((d)->enabled = true)

/* the lowest speed that is fast enough (L), or the highest that is not faster (H) */
static int cpufreq_frequency_table_target(struct cpufreq_policy *p, unsigned int f, unsigned int rel)
{
	int i, low = -1, high = -1;

	f = max(min(f, p->max), p->min);
	for (i = 0; i < ROWS; i++) {
		unsigned int row = p->freq_table[i].frequency;

		if (row < p->min || row > p->max)
			continue;
		if (row <= f && low < 0)
			low = i;
		if (row >= f)
			high = i;
	}
	return rel == CPUFREQ_RELATION_H ? (low >= 0 ? low : high) : (high >= 0 ? high : low);
}
static int scale(struct exynos_cpufreq_domain *d, struct cpufreq_policy *p, unsigned int f)
{
	real_clock = p->cur = f;
	return 0;
}
static int exynos_cpufreq_target(struct cpufreq_policy *p, unsigned int f, unsigned int rel);
static int cpufreq_driver_target(struct cpufreq_policy *p, unsigned int f, unsigned int rel)
{
	f = max(min(f, p->max), p->min);
	return f == p->cur ? 0 : exynos_cpufreq_target(p, f, rel);
}
static int __exynos_cpufreq_target(struct cpufreq_policy *p, unsigned int f, unsigned int rel);
/* Samsung's clock manager: keeps its own idea of the clock */
static int policy_update_with_DM_CALL(int type, u32 lo, u32 hi, unsigned long *f)
{
	*f = max(min(*f, hi), min(lo, hi));
	__exynos_cpufreq_target(&cpu_policy, *f, *f >= hi ? CPUFREQ_RELATION_H : CPUFREQ_RELATION_L);
	dm_clock = *f;
	return 0;
}
