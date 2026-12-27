// Read, write and copy speed of the SM-P610's RAM: stock, overclocked, and
// overclocked with the internal bus (INT, between cores, GPU and RAM) held at
// its top speed and one step lower.
//   rambw <control file> [MHz mV]
// Goes through all of them in turn, so heat and other apps hit each the same
// way, and keeps the best round. Puts back what was set before.
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define MB (1024UL * 1024)
#define SPD (24 * MB)
#define CHN (48 * MB)
#define NT 8
#define TOP 2093000
#define BIG 2080000
#define ROUNDS 4
#define SEC 0.25

enum { READ, WRITE, COPY, DELAY };
static const struct { const char *name; int op, first, last; } tests[] = {
	{ "read, 8 cores", READ, 0, 7 },
	{ "write, 8 cores", WRITE, 0, 7 },
	{ "copy, 8 cores", COPY, 0, 7 },
	{ "read, 4 big cores", READ, 4, 7 },
	{ "write, 4 big cores", WRITE, 4, 7 },
	{ "copy, 4 big cores", COPY, 4, 7 },
	{ "copy, 1 big core", COPY, 5, 5 },
	{ "delay (ns)", DELAY, 5, 5 },
};
#define TESTS (int)(sizeof(tests) / sizeof(tests[0]))

static char *src[NT], *dst[NT];
static uint32_t *chain;
static volatile int go, stop;
static struct { uint64_t n; char pad[120]; } done[NT];
static int op, bus, cmin, cmax, imin, imax;

/* RAM overclocked?, lowest and highest speed of the internal bus */
static const struct { int oc, lo, hi; } modes[] = {
	{ 0, 0, 667000 }, { 1, 0, 667000 }, { 1, 667000, 667000 }, { 1, 0, 533000 },
};
#define MODES (int)(sizeof(modes) / sizeof(modes[0]))
static const char *ctl;

static double now(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec * 1e-9;
}
static void pin(int cpu)
{
	cpu_set_t s;
	CPU_ZERO(&s);
	CPU_SET(cpu, &s);
	sched_setaffinity(0, sizeof(s), &s);
}

static void rd(const char *p, size_t n)
{
	const char *e = p + n;
	__asm__ volatile(
		"1: ldp q0,q1,[%0]\n ldp q2,q3,[%0,#32]\n"
		"prfm pldl1strm,[%0,#512]\n"
		"add %0,%0,#64\n cmp %0,%1\n b.lo 1b\n"
		: "+r"(p) : "r"(e) : "v0", "v1", "v2", "v3", "cc", "memory");
}
static void wr(char *p, size_t n)
{
	char *e = p + n;
	__asm__ volatile(
		"movi v0.16b,#0x5a\n"
		"1: stp q0,q0,[%0]\n stp q0,q0,[%0,#32]\n"
		"add %0,%0,#64\n cmp %0,%1\n b.lo 1b\n"
		: "+r"(p) : "r"(e) : "v0", "cc", "memory");
}
static void cp(char *d, const char *s, size_t n)
{
	const char *e = s + n;
	__asm__ volatile(
		"1: ldp q0,q1,[%0]\n ldp q2,q3,[%0,#32]\n"
		"prfm pldl1strm,[%0,#512]\n"
		"stp q0,q1,[%1]\n stp q2,q3,[%1,#32]\n"
		"add %0,%0,#64\n add %1,%1,#64\n cmp %0,%2\n b.lo 1b\n"
		: "+r"(s), "+r"(d) : "r"(e)
		: "v0", "v1", "v2", "v3", "cc", "memory");
}

static void *worker(void *a)
{
	long id = (long)a;
	uint64_t n = 0;

	pin(id);
	while (!go)
		;
	while (!stop)
		for (size_t o = 0; o < SPD && !stop; o += MB / 4) {
			if (op == READ)
				rd(src[id] + o, MB / 4);
			else if (op == WRITE)
				wr(dst[id] + o, MB / 4);
			else
				cp(dst[id] + o, src[id] + o, MB / 4);
			n += MB / 4;
		}
	done[id].n = n;
	return 0;
}
static double bandwidth(int t)
{
	pthread_t th[NT];
	uint64_t s = 0;
	double a, b;

	op = tests[t].op;
	go = stop = 0;
	for (long i = tests[t].first; i <= tests[t].last; i++)
		pthread_create(&th[i], 0, worker, (void *)i);
	usleep(20000);
	a = now();
	go = 1;
	usleep(SEC * 1e6);
	stop = 1;
	b = now();
	for (int i = tests[t].first; i <= tests[t].last; i++)
		pthread_join(th[i], 0), s += done[i].n;
	return s / (b - a) / 1e9;
}
static double latency(void)
{
	uint32_t p = 0;
	long n = 0;
	double a = now(), b;

	pin(5);
	do {
		for (int i = 0; i < 20000; i++)
			p = chain[p * 16UL];
		n += 20000;
		b = now();
	} while (b - a < 0.15);
	__asm__ volatile("" : : "r"(p));
	return (b - a) / n * 1e9;
}

/* a finished copy must be the original, bit by bit */
static uint64_t bad, checked;
static void *compare(void *a)
{
	long id = (long)a;
	uint64_t *s = (uint64_t *)src[id], *d = (uint64_t *)dst[id], n = 0;

	pin(id);
	cp(dst[id], src[id], SPD);
	for (size_t i = 0; i < SPD / 8; i++)
		n += s[i] != d[i] || s[i] != (i + 1) * 0x9E3779B97F4A7C15ULL;
	__atomic_fetch_add(&bad, n, __ATOMIC_RELAXED);
	__atomic_fetch_add(&checked, SPD, __ATOMIC_RELAXED);
	return 0;
}

static void hold(int fd, int v) { if (write(fd, &v, 4) != 4) puts("hold failed"); }

static const char *path(const char *p)
{
	static char b[4][256];
	static int n;
	const char *r = getenv("P610_ROOT");

	n = (n + 1) & 3;
	snprintf(b[n], 256, "%s%s", r ? r : "", p);
	return b[n];
}
static int bus_khz(void)
{
	FILE *f = fopen(path("/sys/class/devfreq/17000020.devfreq_int/cur_freq"), "r");
	int v = 0;

	if (f) {
		if (fscanf(f, "%d", &v) != 1)
			v = 0;
		fclose(f);
	}
	return v;
}

static int put(const char *s, int lo, int hi)
{
	int fd = open(ctl, O_WRONLY), r;

	/* let the RAM slow down first */
	hold(bus, 0);
	hold(imin, 0);
	hold(cmin, 0);
	hold(cmax, 1352000);
	usleep(150000);
	r = fd < 0 ? -1 : write(fd, s, strlen(s));
	if (fd >= 0)
		close(fd);
	hold(cmax, BIG);
	hold(cmin, BIG);
	hold(imax, hi);
	hold(imin, lo);
	hold(bus, TOP);
	usleep(150000);
	return r < 0 ? -1 : 0;
}

/* the lab module and the kernel's own control take different words */
static void command(char *b, size_t n, unsigned int khz, unsigned int uv)
{
	unsigned int m = (khz * 6ULL / 1000 + 13) / 26;

	if (khz <= TOP)
		snprintf(b, n, "stock");
	else if (strstr(ctl, "/proc/"))
		snprintf(b, n, "raw %u %u %u 2093", m, uv, m * 13000 / 3);
	else
		snprintf(b, n, "%u %u", m * 13000 / 3, uv);
}

int main(int argc, char **argv)
{
	unsigned int khz = 2249000, uv = 831250, khz0 = TOP, uv0 = 0;
	double best[MODES][TESTS] = { { 0 } };
	int ibus[MODES] = { 0 };
	char word[2][64], back[64];
	FILE *f;

	if (argc < 2)
		return 1;
	ctl = argv[1];
	if (argc > 3) {
		khz = atoi(argv[2]) * 1000;
		uv = atof(argv[3]) * 1000;
	}
	f = fopen(ctl, "r");
	if (!f || fscanf(f, "top %u kHz %u uV", &khz0, &uv0) != 2)
		return puts("Can't read the RAM control."), 1;
	fclose(f);
	command(word[0], 64, TOP, 0);
	command(word[1], 64, khz, uv);
	command(back, 64, khz0, uv0);

	bus = open(path("/dev/bus_throughput"), O_RDWR);
	cmin = open(path("/dev/cluster1_freq_min"), O_RDWR);
	cmax = open(path("/dev/cluster1_freq_max"), O_RDWR);
	imin = open(path("/dev/device_throughput"), O_RDWR);
	imax = open(path("/dev/device_throughput_max"), O_RDWR);
	if (bus < 0 || cmin < 0 || cmax < 0 || imin < 0 || imax < 0)
		return puts("Can't hold the clocks, this needs root."), 1;

	for (int i = 0; i < NT; i++) {
		src[i] = mmap(0, SPD, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		dst[i] = mmap(0, SPD, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (src[i] == MAP_FAILED || dst[i] == MAP_FAILED)
			return puts("Not enough free memory"), 1;
		for (size_t k = 0; k < SPD / 8; k++)
			((uint64_t *)src[i])[k] = (k + 1) * 0x9E3779B97F4A7C15ULL;
		memset(dst[i], 1, SPD);
	}
	chain = mmap(0, CHN, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	uint32_t n = CHN / 64, *perm = malloc(n * 4UL);
	if (chain == MAP_FAILED || !perm)
		return puts("Not enough free memory"), 1;
	for (uint32_t i = 0; i < n; i++)
		perm[i] = i;
	srand(1);
	for (uint32_t i = n - 1; i > 0; i--) {
		uint32_t j = (((uint32_t)rand() << 8) ^ rand()) % i, t = perm[i];
		perm[i] = perm[j];
		perm[j] = t;
	}
	for (uint32_t i = 0; i < n; i++)
		chain[perm[i] * 16UL] = perm[(i + 1) % n];
	free(perm);

	printf("measuring, about 45 seconds");
	fflush(stdout);
	for (int r = 0; r < ROUNDS; r++)
		for (int s = 0; s < MODES; s++) {
			pthread_t th[NT];

			if (put(word[modes[s].oc], modes[s].lo, modes[s].hi)) {
				put(back, 0, 667000);
				printf("\nThe kernel refused '%s'.\n", word[modes[s].oc]);
				return 1;
			}
			printf(".");
			fflush(stdout);
			for (int t = 0; t < TESTS; t++) {
				double v = tests[t].op == DELAY ? latency() : bandwidth(t);

				if (tests[t].op == DELAY ? !best[s][t] || v < best[s][t] : v > best[s][t])
					best[s][t] = v;
				if (!t)		/* right after all cores pulled at once */
					ibus[s] = bus_khz();
			}
			if (!modes[s].oc)
				continue;
			for (long i = 0; i < NT; i++)
				pthread_create(&th[i], 0, compare, (void *)i);
			for (int i = 0; i < NT; i++)
				pthread_join(th[i], 0);
		}
	if (put(back, 0, 667000))
		puts("\nCouldn't put the old RAM speed back, please restart the tablet.");

	printf("\n%-18s", "RAM MHz");
	for (int m = 0; m < MODES; m++)
		printf("%8d", modes[m].oc ? khz / 1000 : TOP / 1000);
	printf("   gain\n%-18s", "internal bus MHz");
	for (int m = 0; m < MODES; m++)
		printf("%8d", ibus[m] / 1000);
	printf("\n");
	for (int t = 0; t < TESTS; t++) {
		printf("%-18s", tests[t].name);
		for (int m = 0; m < MODES; m++)
			printf("%8.2f", best[m][t]);
		printf("  %+5.1f%%\n", (best[1][t] / best[0][t] - 1) * 100);
	}
	printf("copies checked: %.1f GB, %llu wrong\n", checked / 1e9, (unsigned long long)bad);
	return bad ? 2 : 0;
}
