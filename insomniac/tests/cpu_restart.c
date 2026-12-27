/*
 * Restart and deep sleep: the CPU driver has to slow both clusters down with
 * every governor and minimum speed, and it may not wait forever.
 */
static const char * const governors[] = { "schedutil", "performance" };
static const unsigned int little[] = { 2054000, 1742000, 1534000, 1040000, 598000, 403000 };
static const unsigned int big[] = { 2704000, 2496000, 2314000, 1352000, 936000, 520000 };

static int check(int id, const char *governor, int min_row, int state)
{
	const unsigned int *table = id ? big : little;
	unsigned int want, before, min = table[min_row];
	struct cpufreq_governor gov;
	int i;

	for (i = 0; i < ROWS; i++) {
		freq_table[i].frequency = table[i];
		freq_table[i].driver_data = i;
	}
	freq_table[ROWS].frequency = CPUFREQ_TABLE_END;
	strcpy(gov.name, governor);
	memset(&cpu_policy, 0, sizeof(cpu_policy));
	memset(&dom, 0, sizeof(dom));
	cpu_policy.governor = &gov;
	cpu_policy.min = min;
	cpu_policy.max = table[0];
	cpu_policy.freq_table = freq_table;
	dom.id = id;
	dom.enabled = true;
	dom.freq_table = freq_table;
	dom.dm_list.next = &elsewhere;
	dom.min_freq = table[ROWS - 1];
	dom.max_freq = table[0];
	dom.resume_freq = id ? 1352000 : 1040000;
	dom.pm_qos_min_class = QOS_MIN;
	dom.pm_qos_max_class = QOS_MAX;
	dom.min_qos_req.class = QOS_MIN;
	dom.max_qos_req.class = QOS_MAX;
	qos[QOS_MIN] = dom.min_freq;
	qos[QOS_MAX] = dom.max_freq;
	dom.old = dm_clock = real_clock = cpu_policy.cur = strcmp(governor, "performance") ? max(min, table[3]) : table[0];
	before = dom.old;
	system_state = state;
	locks = 0;

	if (setjmp(stuck)) {
		printf("  %s, %-11s min %7u, %s: waits forever   FAILED\n", id ? "big   " : "little",
			governor, min, state ? "restart" : "sleep  ");
		return 1;
	}
	__exynos_cpufreq_suspend(&dom);
	want = state && id ? dom.min_freq : dom.resume_freq;
	i = dom.old <= want && real_clock == dom.old && cpu_policy.min == min && !dom.enabled &&
	    dm_clock == dom.old;
	printf("  %s, %-11s min %7u, %s: %7u -> %7u", id ? "big   " : "little", governor, min,
		state ? "restart" : "sleep  ", before, dom.old);
	if (!state) {
		/* schedutil asks for the minimum meanwhile, that may not confuse anything */
		cpufreq_driver_target(&cpu_policy, min, CPUFREQ_RELATION_L);
		__exynos_cpufreq_resume(&dom);
		printf(", awake %7u", dom.old);
		if (strcmp(governor, "performance") && min <= want)
			before = want;	/* the governor chooses its next speed on its own */
		i &= dom.enabled && dom.old == before && real_clock == before && dm_clock == before &&
		     !dom.held_freq && cpu_policy.min == min;
	}
	printf("  %s\n", i ? "ok" : "FAILED");
	return !i;
}

int main(void)
{
	int id, g, m, state, bad = 0;

	for (state = 0; state < 2; state++)
		for (id = 0; id < 2; id++)
			for (g = 0; g < ARRAY_SIZE(governors); g++)
				/* the lowest minimum, one in the middle, and minimum = maximum */
				for (m = ROWS - 1; m >= 0; m -= m == 3 ? 3 : 2)
					bad += check(id, governors[g], m, state);
	return bad != 0;
}
