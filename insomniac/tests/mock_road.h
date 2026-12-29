/* comes after mock.h: the clock registers and a firmware that obeys the table */
#define PM_ROAD
#define min_t(t, a, b)		((t)(a) < (t)(b) ? (t)(a) : (t)(b))
#define roundup(a, b)		(((a) + (b) - 1) / (b) * (b))
#define div_s64(a, b)		((s64)(a) / (b))
#define abs(x)			((x) < 0 ? -(x) : (x))
#define udelay(x)		((void)0)
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;

static u8 regs[0x2000];
static int lose;	/* the n-th write to the SRAM gets lost */
#define reg(o)			(*(u32 *)(regs + (o)))
#define readl(p)		(*(volatile u32 *)(p))
#define writel(v, p)		(*(volatile u32 *)(p) = (v))
#undef __raw_writel
#define __raw_writel(v, p)	do { if (ram_fast()) { puts("WRONG  a write while the RAM is fast"); exit(1); } \
	if (!lose || --lose) *(volatile u32 *)(p) = (v); } while (0)
#undef pm_qos_update_request
#define pm_qos_update_request(q, v)	do { qos_limit = (v); firmware(); } while (0)

static bool ram_fast(void) { return ram_busy || qos_limit > 2000000; }

/* the fastest speed uses row 0, the limit's 1539 MHz row 3 */
static void firmware(void)
{
	u8 *row = dump + 0x12568 + (ram_fast() ? 0 : 30);

	reg(0x1018) = row[5]; reg(0x101c) = row[3]; reg(0x1020) = row[4];
	reg(0x1820) = row[9]; reg(0x1824) = row[7]; reg(0x1828) = row[8];
	reg(0x100) = 0xa0000000 | *(u32 *)(dump + 0x12540 + 4 * row[1]);
	reg(0x10c) = row[1] ? 0 : 0xc4ec;
	reg(0x120) = 0xa0f60410;
	reg(0x140) = 0xa0cd0410;
}

static int fvmap_write_volt(int id, u32 rate, u32 uV)
{
	if (id != ACPM_DVFS_INT || rate != 533000)
		return -EINVAL;
	*(u32 *)(dump + 0x12670) = uV;
	return 0;
}
