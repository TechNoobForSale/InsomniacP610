// SPDX-License-Identifier: GPL-2.0
/*
 * Insomniac P610 lab module 2, read-only: copies of the power firmware's SRAM
 * and of the bootloader's parameter table for analysis.
 *
 * Only the part of the SRAM that Samsung's own ramdump copies is read
 * (dump-base/dump-size in the device tree). The 12 KB below it are left out:
 * they read as zeros here.
 */
#include <linux/io.h>
#include <linux/kallsyms.h>
#include <linux/module.h>
#include <linux/proc_fs.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>

#define ACPM_SIZE	0x15000		/* second reg of acpm_ipc */
#define ACPM_FIRST	0x03000		/* 0x203c000 - 0x2039000 */

/*
 * The table's address as in ect_parser.c. Don't read it from ect_address: that
 * variable only ever gets this one value, so clang turned it into a flag (1).
 */
#define ECT_VA		(VMALLOC_START + 0xF6000000 + 0x02D00000)
#define ECT_MAX		0x40000

static struct proc_dir_entry *dir;
static void __iomem *sram;
static void *ect;	/* a copy, made with faults caught */
static size_t ect_len;

/* one page per read, so that a copy is complete up to a page that hangs */
static ssize_t acpm_read(struct file *f, char __user *ubuf, size_t n, loff_t *pos)
{
	loff_t start = *pos;
	ssize_t ret;
	u32 *page;
	int i;

	if (start < 0 || start >= ACPM_SIZE)
		return 0;
	if (start & (SZ_4K - 1) || n < SZ_4K)
		return -EINVAL;

	page = kzalloc(SZ_4K, GFP_KERNEL);
	if (!page)
		return -ENOMEM;
	if (start >= ACPM_FIRST) {
		pr_info("insomniac_fw: page 0x%llx\n", start);
		for (i = 0; i < SZ_4K / 4; i++)
			page[i] = __raw_readl(sram + start + i * 4);
	}
	ret = copy_to_user(ubuf, page, SZ_4K) ? -EFAULT : SZ_4K;
	if (ret > 0)
		*pos += ret;
	kfree(page);

	return ret;
}

static ssize_t ect_read(struct file *f, char __user *ubuf, size_t n, loff_t *pos)
{
	return simple_read_from_buffer(ubuf, n, pos, ect, ect_len);
}

static const struct file_operations acpm_fops = {
	.owner = THIS_MODULE, .read = acpm_read, .llseek = default_llseek,
};

static const struct file_operations ect_fops = {
	.owner = THIS_MODULE, .read = ect_read, .llseek = default_llseek,
};

static int __init lab_init(void)
{
	void __iomem **psram = (void *)kallsyms_lookup_name("acpm_srambase");
	void __iomem **pfv = (void *)kallsyms_lookup_name("sram_fvmap_base");
	phys_addr_t *psize = (void *)kallsyms_lookup_name("ect_size");
	int ret;

	if (!psram || !psize)
		return -ENXIO;
	sram = *psram;
	if ((unsigned long)sram < VMALLOC_START || (unsigned long)sram >= VMALLOC_END)
		return -ENXIO;

	ect_len = *psize;
	if (!ect_len || ect_len > ECT_MAX)
		return -ENXIO;
	ect = vzalloc(ect_len);
	if (!ect)
		return -ENOMEM;
	ret = probe_kernel_read(ect, (void *)ECT_VA, ect_len);
	if (ret || memcmp(ect, "PARA", 4))
		pr_info("insomniac_fw: ect not readable (%d), first bytes %4ph\n", ret, ect);
	pr_info("insomniac_fw: table at 0x%lx, ect 0x%zx bytes\n",
		pfv && *pfv ? (long)(*pfv - sram) : -1L, ect_len);

	dir = proc_mkdir("insomniac_fw", NULL);
	if (!dir) {
		vfree(ect);
		return -ENOMEM;
	}
	proc_create("acpm", 0400, dir, &acpm_fops);
	proc_create("ect", 0400, dir, &ect_fops);

	return 0;
}

static void __exit lab_exit(void)
{
	remove_proc_subtree("insomniac_fw", NULL);
	vfree(ect);
}

module_init(lab_init);
module_exit(lab_exit);
MODULE_LICENSE("GPL");
