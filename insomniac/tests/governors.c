/*
 * Drives the GPU driver's own governors with a full and with a light load.
 * The tables are the tablet's (device tree) plus the three new speeds, made
 * the way add_faster_clocks() makes them.
 */
#define ROWS	14
static const int rows[ROWS][4] = {	/* kHz, min and max load, ticks before going down */
	{ 1196000, 90, 100, 1 }, { 1150500, 90, 97, 1 }, { 1105000, 90, 97, 1 },
	{ 1053000, 95, 97, 1 }, { 949000, 56, 90, 1 }, { 839000, 58, 90, 1 },
	{ 764000, 58, 90, 5 }, { 683000, 53, 70, 4 }, { 572000, 50, 70, 3 },
	{ 546000, 50, 70, 3 }, { 455000, 54, 70, 3 }, { 385000, 56, 70, 3 },
	{ 338000, 48, 70, 2 }, { 260000, 48, 70, 1 },
};
static dvfs_clock_info clocks[ROWS];
static struct dvfs_info info;

int gpex_clock_get_table_idx(int clock)
{
	int i;

	for (i = 0; i < ROWS; i++)
		if (rows[i][0] == clock)
			return i;
	return -1;
}

/* @work: load in percent of what the GPU does at 1053 MHz */
static int run(int governor, int lock, int work, int *low)
{
	int i, util, clk, high = 0;

	max_lock = lock;
	cur_clock = 260000;
	gpu_dvfs_governor_setting(governor);
	*low = 9999999;
	for (i = 0; i < 2000; i++) {
		util = min(100, (int)((long long)work * 1053000 / cur_clock));
		clk = gpu_dvfs_decide_next_freq(util);
		if (gpex_clock_get_table_idx(clk) < 0)
			return -1;
		cur_clock = min(max(clk, min_lock), max_lock);
		if (gpex_dvfs_set_clock_callback())
			return -1;
		if (i >= 500) {
			high = max(high, cur_clock);
			*low = min(*low, cur_clock);
		}
	}
	return high;
}

/* LineageOS raises the minimum while Static is on its way down (@down) or up */
static void sweep(bool down, int *low, int *high)
{
	int i, was, dir = 0;

	min_lock = 0;
	max_lock = 1105000;
	cur_clock = 1105000;
	gpu_dvfs_governor_setting(G3D_DVFS_GOVERNOR_STATIC);
	*low = 9999999;
	*high = 0;
	for (i = 0; i < 4000; i++) {
		was = cur_clock;
		cur_clock = min(max(gpu_dvfs_decide_next_freq(100), min_lock), max_lock);
		gpex_dvfs_set_clock_callback();
		if (was != cur_clock)
			dir = cur_clock < was ? 1 : 2;
		if (i >= 1000 && cur_clock == 572000 && dir == (down ? 1 : 2))
			min_lock = 764000;
		if (i >= 2000) {
			*low = min(*low, cur_clock);
			*high = max(*high, cur_clock);
		}
	}
}

int main(void)
{
	/* what hKtweaks writes for these names (GPUFreqExynos.java, setGovernor) */
	static const char * const app[] = { "Default", "Interactive", "Static", "Booster" };
	static const int locks[] = { 1053000, 1105000, 1150500, 1196000 };
	int i, k, low, high, bad = 0;

	for (i = 0; i < ROWS; i++) {
		clocks[i].clock = rows[i][0];
		clocks[i].min_threshold = rows[i][1];
		clocks[i].max_threshold = rows[i][2];
		clocks[i].down_staycount = rows[i][3];
	}
	info.table = clocks;
	info.table_size = ROWS;
	info.interactive.highspeed_clock = 764000;
	info.interactive.highspeed_load = 75;
	dvfs = &info;
	for (i = 0; i < G3D_MAX_GOVERNOR_NUM; i++)
		gpu_dvfs_update_start_clk(i, 260000);

	for (i = 0; i < ARRAY_SIZE(app); i++) {
		k = !strcmp(governor_info[i].name, app[i]) && governor_info[i].id == i;
		printf("  hKtweaks' number %d is %s: %s\n", i, app[i], k ? "ok" : "FAILED");
		bad += !k;
	}
	for (i = 0; i < G3D_MAX_GOVERNOR_NUM; i++) {
		printf("  %-12s full load:", governor_info[i].name);
		for (k = 0; k < ARRAY_SIZE(locks); k++) {
			high = run(i, locks[k], 500, &low);
			printf("  limit %d: %d-%d", locks[k] / 1000, low / 1000, high / 1000);
			/* Static ignores the load, Joint follows a prediction that is not built in */
			if (i != G3D_DVFS_GOVERNOR_JOINT && high != locks[k])
				bad++;
			if (i != G3D_DVFS_GOVERNOR_JOINT && i != G3D_DVFS_GOVERNOR_STATIC && low != locks[k])
				bad++;
		}
		high = run(i, 1196000, 20, &low);
		printf("  light: %d-%d\n", low / 1000, high / 1000);
	}
	/* LineageOS asks for at least 764 MHz while the screen has expensive effects */
	min_lock = 764000;
	high = run(G3D_DVFS_GOVERNOR_BOOSTER, 1105000, 500, &low);
	printf("  minimum 764, limit 1105: Booster %d-%d at full load", low / 1000, high / 1000);
	bad += low != 1105000 || high != 1105000;
	high = run(G3D_DVFS_GOVERNOR_BOOSTER, 1105000, 5, &low);
	printf(", %d-%d at light load\n", low / 1000, high / 1000);
	bad += low != 764000 || high != 764000;
	for (i = 0; i < 2; i++) {
		sweep(i, &low, &high);
		printf("  minimum set while Static goes %s: %d-%d\n", i ? "down" : "up", low / 1000,
			high / 1000);
		bad += low != 764000 || high != 1105000;
	}
	printf("  governors: %s\n", bad ? "FAILED" : "ok");

	return bad != 0;
}
