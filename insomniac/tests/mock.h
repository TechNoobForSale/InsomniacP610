/* just enough of the kernel to build the table code on a PC */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

typedef uint8_t u8;
typedef uint32_t u32;

#define __iomem
#define __init
#define ARRAY_SIZE(a)		(sizeof(a) / sizeof((a)[0]))
#define DIV_ROUND_UP(a, b)	(((a) + (b) - 1) / (b))
#define BIT(n)			(1u << (n))
#define HZ			100
#define PAGE_SIZE		4096
#define clamp_t(t, v, a, b)	((t)(v) < (a) ? (t)(a) : (t)(v) > (b) ? (t)(b) : (t)(v))
#define rounddown(a, b)		((a) - (a) % (b))
#define scnprintf		snprintf
#define pr_info(...)		((void)0)
#define pr_err			printf
#define mb()			__sync_synchronize()
#define __raw_readl(p)		(*(volatile u32 *)(p))
#define __raw_writel(v, p)	(*(volatile u32 *)(p) = (v))
#define DEFINE_MUTEX(x)		int x
#define mutex_lock(x)		((void)0)
#define mutex_unlock(x)		((void)0)
#define __ATTR_RW(x)		{ 0 }
#define DECLARE_DELAYED_WORK(n, f)	int n
#define schedule_delayed_work(w, d)	(scheduled = (d))
#define pm_qos_update_request(q, v)	(qos_limit = (v))
#define PM_QOS_BUS_THROUGHPUT_MAX_DEFAULT_VALUE 9999999

struct kobject { int x; };
struct kobj_attribute { int x; };
struct pm_qos_request { int x; };
struct work_struct { int x; };
struct notifier_block { int (*notifier_call)(struct notifier_block *, unsigned long, void *); };

enum { RR_S = 1, RR_W, RR_D, RR_K, RR_M, RR_P, RR_R, RR_B, RR_N, RR_T, RR_C };
enum { NOTIFY_OK, NOTIFY_BAD };
enum { PM_SUSPEND_PREPARE = 3, PM_POST_SUSPEND };
enum { ACPM_DVFS_MIF, ACPM_DVFS_INT };

static unsigned int reset_reason = RR_R;
static int scheduled = -1;
static u32 qos_limit = 9999999;
static bool ram_busy;	/* somebody ignores the limit */

static void msleep(int ms) { }
static bool sysfs_streq(const char *a, const char *b)
{
	size_t n = strlen(b);

	return !strncmp(a, b, n) && (!a[n] || a[n] == '\n');
}
/* the PLL runs at twice the RAM's clock */
static unsigned int fvmap_read_pll(int id)
{
	return ram_busy ? 4498000 : qos_limit < 2000000 ? 3078000 : 4186000;
}
static int fvmap_write_volt(int id, u32 rate, u32 uV);

struct fvmap_header { u8 bytes[24]; };
#ifdef GPU_TEST
static u32 sram_read(const void *p);
static void sram_write(u32 v, void *p);
#endif

static u8 dump[0x15000], stock_dump[0x15000];
static int load(const char *name)
{
	FILE *f = fopen(name, "rb");
	int ok = f && fread(dump, 1, sizeof(dump), f) == sizeof(dump);

	if (f)
		fclose(f);
	memcpy(stock_dump, dump, sizeof(dump));
	if (!ok)
		puts("the dump has to be 0x15000 bytes long");
	return ok;
}
