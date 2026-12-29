
static int fvmap_write_volt(int id, u32 rate, u32 uV) { wr(TOP_VOLT, uV); return 0; }

static int failed;
static void ok(const char *what, bool good)
{
	printf("  %-62s %s\n", what, good ? "ok" : "FAILED");
	failed += !good;
}
static bool is_stock(void) { return !memcmp(dump, stock_dump, sizeof(dump)); }
#define PUT(file, text) file##_store(NULL, NULL, text, strlen(text))

int main(int argc, char **argv)
{
	struct notifier_block nb;
	struct ram_top t = { STOCK_M, 0, 0 };
	bool good = true;
	int i, m;

	if (!load(argv[1]))
		return 1;
	sram = dump;
	cur.m = STOCK_M;
	cur.uV = stock_uV = rd(TOP_VOLT);
	printf("  stock: pll %x, rate %u, %u uV, phy %x\n", rd(TOP_PLL), rd(TOP_RATE), rd(TOP_VOLT), rd(TOP_PHY));
	ok("table header as expected", rd(DIRECTORY) == 0xac2 && rd(DIRECTORY + 4) == TOP_TIMING - 0x13000 &&
		rd(DIRECTORY + 8) == RAM_WORDS && rd(DIRECTORY + 12) == 11);
	ok("the formulas give the stock timings bit by bit", holds(&cur));
	if (failed)
		return 1;

	for (m = STOCK_M; m <= MAX_M; m++) {
		t.m = m;
		put(&t);
		good &= holds(&t) && rd(TOP_PHY) == PHY_WORD;
		for (i = 0; i < sizeof(dump) / 4; i++) {
			u32 off = i * 4;

			if (rd(off) != ((u32 *)stock_dump)[i])
				good &= off == TOP_PLL || (off >= TOP_TIMING && off < TOP_TIMING + 4 * RAM_WORDS);
		}
	}
	ok("every speed changes only the PLL and the fastest timing set", good);
	t.m = STOCK_M;
	put(&t);
	ok("back at stock, all bytes the same", is_stock());

	boot_fn(NULL);
	ok("after the boot: 2249 MHz at 831.25 mV", cur.m == 519 && rd(TOP_VOLT) == 831250 && holds(&cur));
	ram_pm(&nb, PM_SUSPEND_PREPARE, NULL);
	ok("deep sleep: stock table", is_stock());
	ok("deep sleep: a write is refused", PUT(ram_top, "2132 775") == -EBUSY && is_stock());
	ram_pm(&nb, PM_POST_SUSPEND, NULL);
	ok("awake: the fast speed is back", cur.m == 519 && holds(&cur));
	PUT(ram_boot, "2184 800");
	boot_fn(NULL);
	ok("ram_boot changes it later on", cur.m == 504 && rd(TOP_VOLT) == 800000);
	ram_busy = true;
	ok("RAM in use at the top speed: refused, nothing written", PUT(ram_top, "2249 831") == -EBUSY && holds(&cur) && cur.m == 504);
	ram_busy = false;
	ok("out of range: refused", PUT(ram_top, "2300 800") == -EINVAL && PUT(ram_top, "2249 900") == -EINVAL && PUT(ram_top, "x") == -EINVAL);
	PUT(ram_top, "stock\n");
	ok("stock", is_stock());
	boot_state = BOOT_WAITS;
	PUT(ram_top, "stock");
	boot_fn(NULL);
	ok("a write to ram_top before the timer cancels it", boot_state == BOOT_OFF && is_stock());
	reset_reason = RR_D;
	good = insomniac_last_run_crashed();
	reset_reason = RR_R;
	ok("a watchdog reset counts as a crash, a restart doesn't", good && !insomniac_last_run_crashed());

	return failed != 0;
}
