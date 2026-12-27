
/* runs the extension and saves the table, also after each write to its header */
static int steps;
static void save(const char *name)
{
	FILE *f = fopen(name, "wb");

	fwrite(dump, 1, sizeof(dump), f);
	fclose(f);
}
static u32 sram_read(const void *p) { return *(volatile u32 *)p; }
static void sram_write(u32 v, void *p)
{
	char name[16];

	*(volatile u32 *)p = v;
	if (steps && (u8 *)p < dump + 0x12400 + FVMAP_SPARE) {
		snprintf(name, sizeof(name), "mid%d.bin", steps++);
		save(name);
	}
}
int main(int argc, char **argv)
{
	int ret;

	if (!load(argv[1]))
		return 1;
	steps = 1;
	ret = fvmap_sram_extend(dump + 0x12400, 4, gpu_extra, ARRAY_SIZE(gpu_extra), 0x3ff0007, 16);
	steps = 0;
	save("extended.bin");
	printf("  %d speeds now, a second run is refused: %s\n", ret,
		fvmap_sram_extend(dump + 0x12400, 4, gpu_extra, ARRAY_SIZE(gpu_extra), 0x3ff0007, 16) < 0 ? "ok" : "FAILED");
	return ret < 0;
}
