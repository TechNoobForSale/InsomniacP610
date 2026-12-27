// RAM test for the Galaxy Tab S6 Lite with an Insomniac kernel.
//   ramcheck <seconds>
// Holds the RAM at its fastest speed, measures GB/s and delay, then writes and
// checks patterns with all 8 cores. Exit code 0: clean, 2: wrong bits, 1: other.
#define _GNU_SOURCE
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define MB (1024UL * 1024)
#define BUF (64 * MB)
#define SPD (24 * MB)
#define CHN (48 * MB)
#define NT 8
#define TOP 2093000

static uint64_t *buf[NT];
static uint32_t *chain;
static volatile int go, stop;
static uint64_t done[NT];
static atomic_ulong errors;
static double t_end;
static pthread_mutex_t plock = PTHREAD_MUTEX_INITIALIZER;
static int printed;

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

/* the same speed measurement as in ramtest, so the numbers compare */
static inline void rd(const char *p, size_t n)
{
	const char *e = p + n;
	__asm__ volatile(
		"1: ldp q0,q1,[%0]\n ldp q2,q3,[%0,#32]\n"
		"prfm pldl1strm,[%0,#512]\n"
		"add %0,%0,#64\n cmp %0,%1\n b.lo 1b\n"
		: "+r"(p) : "r"(e) : "v0", "v1", "v2", "v3", "cc", "memory");
}
static void *reader(void *a)
{
	long id = (long)a;
	pin(id);
	while (!go)
		;
	while (!stop)
		for (size_t o = 0; o < SPD && !stop; o += MB) {
			rd((char *)buf[id] + o, MB);
			done[id] += MB;
		}
	return 0;
}
static double bandwidth(double sec)
{
	pthread_t t[NT];
	go = stop = 0;
	memset(done, 0, sizeof(done));
	for (long i = 0; i < NT; i++)
		pthread_create(&t[i], 0, reader, (void *)i);
	usleep(30000);
	double a = now();
	go = 1;
	usleep(sec * 1e6);
	stop = 1;
	double b = now();
	uint64_t s = 0;
	for (int i = 0; i < NT; i++)
		pthread_join(t[i], 0), s += done[i];
	return s / (b - a) / 1e9;
}
static double latency(void)
{
	uint32_t p = 0;
	long n = 0;
	pin(5);
	double a = now(), b;
	do {
		for (int i = 0; i < 20000; i++)
			p = chain[p * 16UL];
		n += 20000;
		b = now();
	} while (b - a < 0.12);
	__asm__ volatile("" : : "r"(p));
	return (b - a) / n * 1e9;
}

/* what belongs at word i in pass p: random bits, or all wires flipping at once */
static inline uint64_t want(uint64_t i, uint64_t p)
{
	switch (p & 3) {
	case 0:
	case 2: {
		uint64_t x = (i + 1) * 0x9E3779B97F4A7C15ULL ^ p * 0xD1B54A32D192ED03ULL;
		return x ^ x >> 29;
	}
	case 1:
		return (i & 1) ? ~0ULL : 0;
	default:
		return (i & 1) ? 0xAAAA5555AAAA5555ULL : 0x5555AAAA5555AAAAULL;
	}
}
static void *checker(void *a)
{
	long id = (long)a;
	uint64_t *b = buf[id], n = BUF / 8;
	pin(id);
	for (uint64_t p = id * 7; now() < t_end; p++) {
		for (uint64_t i = 0; i < n; i++)
			b[i] = want(i, p);
		/* far more than the caches hold, so this comes from the RAM */
		for (int r = 0; r < 2; r++) {
			for (uint64_t i = 0; i < n; i++) {
				uint64_t v = *(volatile uint64_t *)&b[i], w = want(i, p);
				if (__builtin_expect(v == w, 1))
					continue;
				atomic_fetch_add(&errors, 1);
				pthread_mutex_lock(&plock);
				if (printed++ < 4)
					printf("  wrong bits %016llx (core %ld, pattern %d, again: %s)\n",
						(unsigned long long)(v ^ w), id, (int)(p & 3),
						*(volatile uint64_t *)&b[i] == w ? "right" : "wrong");
				pthread_mutex_unlock(&plock);
				b[i] = w;
			}
			if (atomic_load(&errors) > 1000)
				return 0;
		}
		done[id] += 3 * BUF;
	}
	return 0;
}

static char *line(const char *f, char *b, int n)
{
	int fd = open(f, O_RDONLY), r = fd < 0 ? 0 : read(fd, b, n - 1);
	if (fd >= 0)
		close(fd);
	b[r > 0 ? r : 0] = 0;
	b[strcspn(b, "\n")] = 0;
	return b;
}
static int hold(int fd, int v) { return write(fd, &v, 4) == 4 ? 0 : -1; }
static const char *path(const char *p)
{
	static char b[4][256];
	static int n;
	const char *r = getenv("P610_ROOT");
	n = (n + 1) & 3;
	snprintf(b[n], 256, "%s%s", r ? r : "", p);
	return b[n];
}

int main(int argc, char **argv)
{
	int sec = argc > 1 ? atoi(argv[1]) : 10;
	int lo = open(path("/dev/bus_throughput"), O_RDWR);
	int cmin = open(path("/dev/cluster1_freq_min"), O_RDWR);
	int cmax = open(path("/dev/cluster1_freq_max"), O_RDWR);
	const char *rail = getenv("RAIL");
	char a[160], v[32];

	if (lo < 0 || cmin < 0 || cmax < 0) {
		puts("Can't hold the RAM speed, this needs root.");
		return 1;
	}
	for (int i = 0; i < NT; i++) {
		buf[i] = mmap(0, BUF, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (buf[i] == MAP_FAILED)
			return puts("Not enough free memory"), 1;
		memset(buf[i], i + 1, BUF);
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

	hold(cmax, 1352000);
	hold(cmin, 1352000);
	hold(lo, TOP);
	usleep(200000);
	line(path("/sys/kernel/insomniac/ram_top"), a, sizeof(a));
	if (!*a)	/* kernel 0.1 with the lab module */
		line(path("/proc/insomniac_ram"), a, sizeof(a));
	if (rail)
		line(rail, v, sizeof(v));
	/* the best of several rounds: other apps only ever take speed away */
	double bw = 0, l = 1e9;
	for (int i = 0; i < 6; i++) {
		double x = bandwidth(0.35), y = latency();
		bw = x > bw ? x : bw;
		l = y < l ? y : l;
	}
	printf("  %s | supply %s uV\n  %.2f GB/s, delay %.1f ns\n", a, rail ? v : "?", bw, l);
	fflush(stdout);
	fsync(1);

	memset(done, 0, sizeof(done));
	pthread_t t[NT];
	hold(cmax, TOP + 1000000);	/* the big cores may push now */
	t_end = now() + sec;
	for (long i = 0; i < NT; i++)
		pthread_create(&t[i], 0, checker, (void *)i);
	uint64_t s = 0;
	for (int i = 0; i < NT; i++)
		pthread_join(t[i], 0), s += done[i];
	unsigned long e = atomic_load(&errors);
	printf("  checked %.0f GB: %lu error%s\n", s / 1e9, e, e == 1 ? "" : "s");
	return e ? 2 : 0;
}
