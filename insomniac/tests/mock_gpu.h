/* just enough of the kernel and the GPU driver for the governors */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define ARRAY_SIZE(a)			((int)(sizeof(a) / sizeof((a)[0])))
#define KERN_EMERG
#define printk				printf
#define dump_stack()			((void)0)
#define GPU_LOG(...)			((void)0)
#define spin_lock_irqsave(l, f)		((void)(f))
#define spin_unlock_irqrestore(l, f)	((void)(f))
#define min(a, b)			((a) < (b) ? (a) : (b))
#define max(a, b)			((a) > (b) ? (a) : (b))

typedef int spinlock_t;
typedef unsigned long long u64;
struct mutex { int x; };
struct delayed_work { int x; };
struct workqueue_struct;
struct kbase_device;

static int cur_clock, max_lock, min_lock;

int gpex_clock_get_table_idx(int clock);
static int gpex_clock_get_cur_clock(void) { return cur_clock; }
static int gpex_clock_get_max_clock(void) { return 1196000; }
static int gpex_clock_get_max_clock_limit(void) { return 1196000; }
static int gpex_clock_get_min_clock(void) { return 260000; }
static int gpex_clock_get_max_lock(void) { return max_lock; }
static int gpex_clock_get_min_lock(void) { return min_lock; }
static int gpex_pm_get_status(bool lock) { return 1; }
static int gpex_clboost_check_activation_condition(void) { return 0; }
static int gpex_dvfs_get_polling_speed(void) { return 10; }
static int gpex_dvfs_set_polling_speed(int ms) { return 0; }

/* the task scheduler's GPU part isn't built into this kernel, these are its dummies */
#define gpex_tsg_get_migov_mode()	0
#define gpex_tsg_get_is_gov_set()	0
#define gpex_tsg_get_governor_type_init()	0
#define gpex_tsg_get_saved_polling_speed()	0
#define gpex_tsg_get_freq_margin()	0
#define gpex_tsg_get_weight_table_idx(i)	0
#define gpex_tsg_get_weight_util(i)	0
#define gpex_tsg_get_util_history(i, j)	0
#define gpex_tsg_get_en_signal()	false
#define gpex_tsg_set_saved_polling_speed(v)	((void)(v))
#define gpex_tsg_set_is_gov_set(v)	((void)(v))
#define gpex_tsg_set_en_signal(v)	((void)(v))
#define gpex_tsg_set_pmqos(v)		((void)(v))
#define gpex_tsg_reset_acc_count()	((void)0)
#define gpex_tsg_input_nr_acc_cnt()	((void)0)
#define gpex_tsg_set_weight_util(i, v)	((void)(v))
#define gpex_tsg_set_weight_freq(v)	((void)(v))
#define gpex_tsg_set_util_history(i, j, v)	((void)(v))
