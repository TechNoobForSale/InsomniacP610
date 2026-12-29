/* The roads' table and logic, against a copy of the firmware. Writes one image
 * per setting into the given directory, for road_switches.py. */
static int failed;
static void ok(const char *what, int good)
{
	printf("%s  %s\n", good ? "ok   " : "WRONG", what);
	failed += !good;
}

static int write_road(const char *s)
{
	return road_store(0, 0, s, strlen(s));
}

static bool all_stock(void)
{
	return !memcmp(dump, stock_dump, sizeof(dump)) && (reg(DIV_MMC) & 1) &&
		qos_limit == 9999999;
}

int main(int argc, char **argv)
{
	static const char * const no[] = { "806", "1222", "936 700", "936 920", "x", "" };
	static const u32 others[][2] = { { MUX_BUSP, 2 }, { MUX_HPM, 4 }, { MUX_EMMC, 5 }, { MUX_AUD_CPU, 5 } };
	struct notifier_block nb;
	char buf[PAGE_SIZE], name[300];
	int good, mhz, i;
	FILE *f;

	if (argc < 3 || !load(argv[1]))
		return 1;
	sram = dump;
	cmu = regs;
	reg(DIV_MMC) = 1;
	firmware();
	stock.uV = rd(INT_ROW1 + 4);
	cur = stock;
	ok("knows the table", road_known());

	good = 1;
	for (mhz = MIN_MHZ; mhz <= MAX_MHZ; mhz += STEP_MHZ) {
		snprintf(buf, sizeof(buf), "%d\n", mhz);
		good &= write_road(buf) > 0 && holds(&cur) && cur.mhz == mhz &&
			road_khz(MUX_CCI, DIV_CCI) == mhz * 1000 &&
			road_khz(MUX_G3D, DIV_G3D) == mhz * 1000 && qos_limit == 9999999;
		snprintf(name, sizeof(name), "%s/road_%d_%u.bin", argv[2], mhz, cur.uV);
		f = fopen(name, "wb");
		good &= f && fwrite(dump, 1, sizeof(dump), f) == sizeof(dump);
		if (f)
			fclose(f);
	}
	ok("832 to 1196 MHz: right clock on both roads", good);
	write_road("936");
	good = cur.uV == stock.uV + 68750;
	write_road("1196");
	good &= cur.uV == stock.uV + 187500;
	write_road("936000 787");
	ok("voltage by itself and by hand, kHz work too", good && cur.mhz == 936 && cur.uV == 787500);
	road_show(0, 0, buf);
	printf("       %s", buf);
	write_road("stock");
	ok("stock is bit by bit the old table", all_stock());

	good = 1;
	for (i = 0; i < ARRAY_SIZE(no); i++)
		good &= write_road(no[i]) == -EINVAL && all_stock();
	ok("refuses clocks and voltages out of range", good);

	good = 1;
	for (i = 0; i < ARRAY_SIZE(others); i++) {
		u32 old = reg(others[i][0]);

		reg(others[i][0]) = others[i][1];
		good &= write_road("936") == -EBUSY && all_stock();
		reg(others[i][0]) = old;
	}
	ok("leaves the PLL alone while somebody else uses it", good);

	ram_busy = 1;
	good = write_road("936") == -EBUSY;
	ram_busy = 0;
	firmware();
	ok("gives up if the RAM doesn't slow down", good && all_stock());

	good = 1;
	for (i = 1; i <= 3; i++) {
		lose = i;
		good &= write_road("936") == -EIO;
		lose = 0;
		good &= all_stock();
	}
	ok("a write that gets lost ends at stock", good);

	write_road("936");
	good = road_pm(&nb, PM_SUSPEND_PREPARE, 0) == NOTIFY_OK && all_stock() &&
		write_road("1040") == -EBUSY;
	reg(DIV_MMC) = 1;		/* what deep sleep leaves behind */
	road_pm(&nb, PM_POST_SUSPEND, 0);
	good &= cur.mhz == 936 && !(reg(DIV_MMC) & 1) && road_khz(MUX_CCI, DIV_CCI) == 936000;
	write_road("stock");
	road_pm(&nb, PM_SUSPEND_PREPARE, 0);
	road_pm(&nb, PM_POST_SUSPEND, 0);
	ok("sleeps with stock clocks and gets the fast ones back", good && all_stock());

	boot = (struct road){ 936, 787500 };
	boot_state = BOOT_WAITS;
	boot_fn(0);
	good = boot_state == BOOT_DONE && cur.mhz == 936;
	write_road("stock");
	boot_state = BOOT_CRASHED;
	boot_fn(0);
	good &= cur.mhz == STOCK_MHZ;
	road_boot_store(0, 0, "962", 3);
	good &= cur.mhz == STOCK_MHZ && boot.mhz == 962;
	boot_state = BOOT_WAITS;
	write_road("stock");
	boot_fn(0);
	good &= boot_state == BOOT_OFF && all_stock();
	boot_state = BOOT_WAITS;
	boot_tries = 0;
	ram_busy = 1;
	scheduled = -1;
	boot_fn(0);
	good &= boot_state == BOOT_WAITS && scheduled == 10 * HZ;
	ram_busy = 0;
	firmware();
	ok("after the boot: once, not after a crash, tries again if busy", good && all_stock());

	return failed != 0;
}
