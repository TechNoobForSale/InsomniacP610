#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/io.h>
#include <linux/debugfs.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <dt-bindings/clock/exynos9610.h>
#include <soc/samsung/cal-if.h>

#include "fvmap.h"
#include "cmucal.h"
#include "vclk.h"
#include "ra.h"

#define FVMAP_SIZE		(SZ_8K)
#define STEP_UV			(6250)

void __iomem *fvmap_base;
void __iomem *sram_fvmap_base;

static int init_margin_table[MAX_MARGIN_ID];
static int volt_offset_percent = 0;

static int __init get_mif_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_MIF] = volt;

	return 0;
}
early_param("mif", get_mif_volt);

static int __init get_int_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_INT] = volt;

	return 0;
}
early_param("int", get_int_volt);

static int __init get_big_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_BIG] = volt;

	return 0;
}
early_param("big", get_big_volt);

static int __init get_lit_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_LIT] = volt;

	return 0;
}
early_param("lit", get_lit_volt);

static int __init get_g3d_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_G3D] = volt;

	return 0;
}
early_param("g3d", get_g3d_volt);

static int __init get_intcam_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_INTCAM] = volt;

	return 0;
}
early_param("intcam", get_intcam_volt);

static int __init get_cam_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_CAM] = volt;

	return 0;
}
early_param("cam", get_cam_volt);

static int __init get_disp_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_DISP] = volt;

	return 0;
}
early_param("disp", get_disp_volt);

static int __init get_g3dm_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_G3DM] = volt;

	return 0;
}
early_param("g3dm", get_g3dm_volt);

static int __init get_cp_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_CP] = volt;

	return 0;
}
early_param("cp", get_cp_volt);

static int __init get_fsys0_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_FSYS0] = volt;

	return 0;
}
early_param("fsys0", get_fsys0_volt);

static int __init get_aud_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_AUD] = volt;

	return 0;
}
early_param("aud", get_aud_volt);

static int __init get_iva_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_IVA] = volt;

	return 0;
}
early_param("iva", get_iva_volt);

static int __init get_score_volt(char *str)
{
	int volt;

	get_option(&str, &volt);
	init_margin_table[MARGIN_SCORE] = volt;

	return 0;
}
early_param("score", get_score_volt);

static int __init get_percent_margin_volt(char *str)
{
	int percent;

	get_option(&str, &percent);
	volt_offset_percent = percent;

	return 0;
}
early_param("volt_offset_percent", get_percent_margin_volt);

int fvmap_set_raw_voltage_table(unsigned int id, int uV)
{
	struct fvmap_header *fvmap_header;
	struct rate_volt_header *fv_table;
	int num_of_lv;
	int idx, i;

	idx = GET_IDX(id);

	fvmap_header = sram_fvmap_base;
	fv_table = sram_fvmap_base + fvmap_header[idx].o_ratevolt;
	num_of_lv = fvmap_header[idx].num_of_lv;

	for (i = 0; i < num_of_lv; i++)
		fv_table->table[i].volt += uV;

	return 0;
}

int fvmap_get_voltage_table(unsigned int id, unsigned int *table)
{
	struct fvmap_header *fvmap_header = fvmap_base;
	struct rate_volt_header *fv_table;
	int idx, i;
	int num_of_lv;

	if (!IS_ACPM_VCLK(id))
		return 0;

	idx = GET_IDX(id);

	fvmap_header = fvmap_base;
	fv_table = fvmap_base + fvmap_header[idx].o_ratevolt;
	num_of_lv = fvmap_header[idx].num_of_lv;

	for (i = 0; i < num_of_lv; i++)
		table[i] = fv_table->table[i].volt;

	return num_of_lv;

}

int fvmap_get_raw_voltage_table(unsigned int id)
{
	struct fvmap_header *fvmap_header;
	struct rate_volt_header *fv_table;
	int idx, i;
	int num_of_lv;
	unsigned int table[20];

	idx = GET_IDX(id);

	fvmap_header = sram_fvmap_base;
	fv_table = sram_fvmap_base + fvmap_header[idx].o_ratevolt;
	num_of_lv = fvmap_header[idx].num_of_lv;

	for (i = 0; i < num_of_lv; i++)
		table[i] = fv_table->table[i].volt;

	for (i = 0; i < num_of_lv; i++)
		printk("dvfs id : %d  %d Khz : %d uv\n", ACPM_VCLK_TYPE | id, fv_table->table[i].rate, table[i]);

	return 0;
}

/*
 * Insomniac: access to single rows of the frequency/voltage table that the
 * power firmware (ACPM) keeps in its SRAM.
 */
static DEFINE_MUTEX(fvmap_lock);

/* the SRAM is device memory: only touch it with whole, aligned words */
#define sram_read(p)		__raw_readl(p)
#define sram_write(v, p)	__raw_writel(v, p)

static struct rate_volt_header *fvmap_rows(unsigned int id, int *num_of_lv)
{
	struct fvmap_header *header = sram_fvmap_base;
	int idx = GET_IDX(id);

	if (!sram_fvmap_base || !fvmap_base || !IS_ACPM_VCLK(id) ||
	    idx >= cmucal_get_list_size(ACPM_VCLK_TYPE))
		return NULL;

	*num_of_lv = header[idx].num_of_lv;
	return sram_fvmap_base + header[idx].o_ratevolt;
}

int fvmap_read_rows(unsigned int id, struct dvfs_rate_volt *rows, int max)
{
	struct rate_volt_header *fv;
	int i, num_of_lv;

	fv = fvmap_rows(id, &num_of_lv);
	if (!fv)
		return -ENODEV;

	for (i = 0; i < num_of_lv && i < max; i++) {
		rows[i].rate = sram_read(&fv->table[i].rate);
		rows[i].volt = sram_read(&fv->table[i].volt);
	}

	return i;
}

int fvmap_write_volt(unsigned int id, unsigned int rate, unsigned int uV)
{
	struct rate_volt_header *fv, *copy;
	int i, num_of_lv, ret = -EINVAL;

	fv = fvmap_rows(id, &num_of_lv);
	if (!fv)
		return -ENODEV;

	copy = fvmap_base +
		((struct fvmap_header *)fvmap_base)[GET_IDX(id)].o_ratevolt;

	mutex_lock(&fvmap_lock);
	for (i = 0; i < num_of_lv; i++) {
		if (sram_read(&fv->table[i].rate) != rate)
			continue;
		sram_write(uV, &fv->table[i].volt);
		copy->table[i].volt = uV;
		/* report what the SRAM really holds now */
		ret = sram_read(&fv->table[i].volt) == uV ? 0 : -EIO;
		break;
	}
	mutex_unlock(&fvmap_lock);

	return ret;
}

/*
 * Find the word in the SRAM that holds the PLL setting of level @lv of a
 * clock that is made by a PLL alone. The layout is not documented, so the
 * result is only used when the setting decodes to the frequencies of the
 * table for the three fastest levels.
 */
static u32 *fvmap_find_pms(unsigned int id, int lv, struct cmucal_pll **ppll)
{
	struct fvmap_header *h;
	struct rate_volt_header *fv;
	struct dvfs_table *tbl;
	struct clocks *clks;
	struct pll_header *plls;
	struct cmucal_clk *clk;
	struct vclk *vclk;
	struct cmucal_pll *pll;
	int num_of_lv, i, how;

	fv = fvmap_rows(id, &num_of_lv);
	vclk = cmucal_get_node(id);
	if (!fv || !vclk || !vclk->list || num_of_lv < 3)
		return NULL;

	h = (struct fvmap_header *)sram_fvmap_base + GET_IDX(id);
	if (h->num_of_pll != 1 || !IS_PLL(vclk->list[0]))
		return NULL;

	clk = cmucal_get_node(vclk->list[0]);
	if (!clk)
		return NULL;
	pll = to_pll_clk(clk);

	clks = sram_fvmap_base + h->o_members;
	plls = sram_fvmap_base + clks->addr[0];
	tbl = sram_fvmap_base + h->o_tables;

	/* 0: the level table holds an index into pms[], 1: pms[] is per level */
	for (how = 0; how < 2; how++) {
		for (i = 0; i < 3; i++) {
			int n = how ? i : tbl->val[i * h->num_of_members];
			u32 pms, m, p, s;
			u64 rate;

			if (n >= plls->level)
				break;
			pms = sram_read(&plls->pms[n]);
			m = (pms >> pll->m_shift) & (BIT(pll->m_width) - 1);
			p = (pms >> pll->p_shift) & (BIT(pll->p_width) - 1);
			s = (pms >> pll->s_shift) & (BIT(pll->s_width) - 1);
			if (!m || !p)
				break;
			rate = 26000ULL * m;
			do_div(rate, p << s);
			if (abs((int)rate - (int)sram_read(&fv->table[i].rate)) > 2000)
				break;
		}
		if (i == 3) {
			*ppll = pll;
			return &plls->pms[how ? lv :
					tbl->val[lv * h->num_of_members]];
		}
	}

	return NULL;
}

/*
 * Replace the fastest level of a PLL-only clock. @rate comes back as the
 * frequency that the PLL can really make. Nothing is written if the layout
 * of the table was not recognised.
 */
int fvmap_set_top_level(unsigned int id, unsigned int *rate, unsigned int uV)
{
	struct cmucal_pll *pll;
	struct vclk *vclk = cmucal_get_node(id);
	struct rate_volt_header *fv, *copy;
	int num_of_lv, idx;
	u32 *word, pms, m, p;
	u64 khz;

	fv = fvmap_rows(id, &num_of_lv);
	if (!fv || !vclk || !vclk->lut)
		return -ENODEV;

	word = fvmap_find_pms(id, 0, &pll);
	if (!word)
		return -EOPNOTSUPP;

	idx = vclk->lut[0].params[0];
	if (!pll->rate_table || idx < 0 || idx >= pll->rate_count)
		return -EOPNOTSUPP;

	/* keep the reference divider of the stock level, no output divider */
	pms = sram_read(word);
	p = (pms >> pll->p_shift) & (BIT(pll->p_width) - 1);
	m = *rate * p / 26000;
	if (!m || m >= BIT(pll->m_width))
		return -ERANGE;
	khz = 26000ULL * m;
	do_div(khz, p);

	pms &= ~((BIT(pll->m_width) - 1) << pll->m_shift);
	pms &= ~((BIT(pll->s_width) - 1) << pll->s_shift);
	pms |= m << pll->m_shift;

	copy = fvmap_base +
		((struct fvmap_header *)fvmap_base)[GET_IDX(id)].o_ratevolt;

	mutex_lock(&fvmap_lock);
	sram_write(uV, &fv->table[0].volt);
	sram_write(pms, word);
	sram_write((u32)khz, &fv->table[0].rate);
	copy->table[0].volt = uV;
	copy->table[0].rate = (u32)khz;
	pll->rate_table[idx].mdiv = m;
	pll->rate_table[idx].sdiv = 0;
	pll->rate_table[idx].rate = (u32)khz * 1000;
	vclk->lut[0].rate = (u32)khz;
	vclk->max_freq = (u32)khz;
	mutex_unlock(&fvmap_lock);

	pr_info("%s: %s top level %u kHz %u uV pms %x (read back %u %u %x)\n",
		__func__, vclk->name, (u32)khz, uV, pms,
		sram_read(&fv->table[0].rate), sram_read(&fv->table[0].volt),
		sram_read(word));

	*rate = (u32)khz;
	return (sram_read(&fv->table[0].rate) == khz &&
		sram_read(&fv->table[0].volt) == uV &&
		sram_read(word) == pms) ? 0 : -EIO;
}

/*
 * Extra speeds above the fastest one of a clock that is made by a PLL alone
 * (the GPU). The firmware's tables have no room for more rows, so a longer
 * copy goes into a part of the SRAM that the firmware leaves empty, and the
 * clock's header is pointed at it. The firmware reads the header on every
 * switch and searches the row by its rate, so nothing else has to know.
 *
 * SRAM offsets from the start of the table: the RAM timings end at 0x15a4 and
 * the saved RAM training starts at 0x1800.
 */
#define FVMAP_SPARE		0x15c0
#define FVMAP_SPARE_END		0x1800
#define FVMAP_MAX_LV		20

struct fvmap_extra {
	u32 rate;		/* kHz, fastest first */
	u32 volt;		/* uV */
	u32 mdiv;		/* the divider P stays, S is 0 */
};

static const struct fvmap_extra gpu_extra[] = {
	{ 1196000, 1093750, 184 },
	{ 1150500, 1043750, 177 },
	{ 1105000, 1000000, 170 },
};

/* insomniac-sram-begin (this part is also built against a copy of the SRAM) */
static int fvmap_sram_extend(void __iomem *sram, int idx,
			     const struct fvmap_extra *extra, int num,
			     u32 pms_mask, u32 m_shift)
{
	void __iomem *hdr = sram + idx * sizeof(struct fvmap_header);
	u32 h[6], old[6], area[(FVMAP_SPARE_END - FVMAP_SPARE) / 4];
	u32 *pll, *rows;
	u8 *tab;
	int lv, npms, size, i, o_mem, o_pll, o_rv, o_tab;

	for (i = 0; i < 6; i++)
		h[i] = old[i] = sram_read(hdr + 4 * i);

	/* one member, and that is a PLL: no muxes, dividers or gates */
	lv = (h[0] >> 8) & 0xff;
	if ((h[0] >> 16) != 0x0101 || (h[1] & 0xffff) || (h[2] & 0xff00) ||
	    lv < 3 || lv + num > FVMAP_MAX_LV || (h[2] & 0xff) >= lv)
		return -EOPNOTSUPP;

	o_mem = h[4] >> 16;
	o_rv = h[5] & 0xffff;
	o_tab = h[5] >> 16;
	if ((o_mem | o_rv | o_tab) & 3 || o_mem >= FVMAP_SPARE ||
	    o_rv >= FVMAP_SPARE || o_tab >= FVMAP_SPARE)
		return -EOPNOTSUPP;
	o_pll = sram_read(sram + o_mem) & 0xffff;
	if ((o_pll & 3) || o_pll >= FVMAP_SPARE)
		return -EOPNOTSUPP;
	npms = sram_read(sram + o_pll + 4) >> 16;
	if (npms < 3 || npms + num > FVMAP_MAX_LV)
		return -EOPNOTSUPP;

	/* member list, PLL, rates with voltages, PLL setting of each level */
	memset(area, 0, sizeof(area));
	area[0] = FVMAP_SPARE + 4;
	pll = area + 1;
	pll[0] = sram_read(sram + o_pll);
	pll[1] = (sram_read(sram + o_pll + 4) & 0xffff) | (npms + num) << 16;
	for (i = 0; i < npms; i++)
		pll[2 + i] = sram_read(sram + o_pll + 8 + 4 * i);
	for (i = 0; i < num; i++)
		pll[2 + npms + i] = (pll[2] & ~pms_mask) | extra[i].mdiv << m_shift;

	rows = pll + 2 + npms + num;
	for (i = 0; i < num; i++) {
		rows[2 * i] = extra[i].rate;
		rows[2 * i + 1] = extra[i].volt;
	}
	for (i = 0; i < 2 * lv; i++)
		rows[2 * num + i] = sram_read(sram + o_rv + 4 * i);
	if (rows[2 * num] >= extra[num - 1].rate)
		return -EOPNOTSUPP;

	tab = (u8 *)(rows + 2 * (lv + num));
	for (i = 0; i < num; i++)
		tab[i] = npms + i;
	for (i = 0; i < lv; i++) {
		tab[num + i] = sram_read(sram + o_tab + (i & ~3)) >> 8 * (i & 3);
		if (tab[num + i] >= npms)
			return -EOPNOTSUPP;
	}

	size = DIV_ROUND_UP((tab + lv + num) - (u8 *)area, 4);
	if (size > ARRAY_SIZE(area))
		return -ENOSPC;

	for (i = 0; i < ARRAY_SIZE(area); i++)
		if (sram_read(sram + FVMAP_SPARE + 4 * i))
			return -EBUSY;
	for (i = 0; i < size; i++)
		sram_write(area[i], sram + FVMAP_SPARE + 4 * i);
	for (i = 0; i < size; i++)
		if (sram_read(sram + FVMAP_SPARE + 4 * i) != area[i])
			return -EIO;

	/*
	 * Now the header, in an order that is valid after each write: the new
	 * PLL list starts with the old one, and a search never gets to the
	 * rows after the slowest one.
	 */
	h[4] = (h[4] & 0xffff) | FVMAP_SPARE << 16;
	h[0] = (h[0] & ~0xff00) | (lv + num) << 8;
	h[5] = (FVMAP_SPARE + (u32)((u8 *)rows - (u8 *)area)) |
	       (FVMAP_SPARE + (u32)(tab - (u8 *)area)) << 16;
	h[2] += num;
	mb();
	sram_write(h[4], hdr + 16);
	sram_write(h[0], hdr);
	sram_write(h[5], hdr + 20);
	sram_write(h[2], hdr + 8);
	mb();

	for (i = 0; i < 6; i++)
		if (sram_read(hdr + 4 * i) != h[i])
			break;
	if (i == 6)
		return lv + num;

	sram_write(old[2], hdr + 8);
	sram_write(old[5], hdr + 20);
	sram_write(old[0], hdr);
	sram_write(old[4], hdr + 16);

	return -EIO;
}
/* insomniac-sram-end */

/* same rows for the kernel: its copy of the table, the PLL's and the clock's */
static int fvmap_extend(unsigned int id, const struct fvmap_extra *extra, int num)
{
	struct fvmap_header *map = fvmap_base;
	struct cmucal_pll_table *pll_table;
	struct rate_volt_header *fv, *copy;
	struct vclk *vclk = cmucal_get_node(id);
	struct vclk_lut *lut;
	struct cmucal_clk *clk;
	struct cmucal_pll *pll;
	unsigned int *params;
	int idx = GET_IDX(id), i, lv, top;
	u32 mask;

	if (!vclk || !vclk->lut || !vclk->list || vclk->num_list != 1 ||
	    !IS_PLL(vclk->list[0]))
		return -EOPNOTSUPP;
	clk = cmucal_get_node(vclk->list[0]);
	if (!clk)
		return -EOPNOTSUPP;
	pll = to_pll_clk(clk);
	top = vclk->lut[0].params[0];
	if (!pll->rate_table || top < 0 || top >= pll->rate_count ||
	    vclk->num_rates != map[idx].num_of_lv)
		return -EOPNOTSUPP;

	/* the speeds have to be what the PLL makes of them, and below its end */
	for (i = 0; i < num; i++)
		if (26000 * extra[i].mdiv / pll->rate_table[top].pdiv != extra[i].rate ||
		    extra[i].rate > 1200000)
			return -ERANGE;

	lut = kcalloc(vclk->num_rates + num, sizeof(*lut), GFP_KERNEL);
	params = kcalloc(num, sizeof(*params), GFP_KERNEL);
	pll_table = kcalloc(pll->rate_count + num, sizeof(*pll_table), GFP_KERNEL);
	if (!lut || !params || !pll_table) {
		lv = -ENOMEM;
		goto err;
	}

	/* the PLL's fields are where they are expected? */
	if (pll->m_shift != 16 || pll->m_width != 10 || pll->p_shift != 8 ||
	    pll->s_shift != 0 || pll->s_width != 3) {
		lv = -EOPNOTSUPP;
		goto err;
	}
	mask = (BIT(pll->m_width) - 1) << pll->m_shift |
	       (BIT(pll->s_width) - 1) << pll->s_shift;
	lv = fvmap_sram_extend(sram_fvmap_base, idx, extra, num, mask, pll->m_shift);
	if (lv < 0)
		goto err;

	memcpy(pll_table, pll->rate_table, pll->rate_count * sizeof(*pll_table));
	memcpy(lut + num, vclk->lut, vclk->num_rates * sizeof(*lut));
	for (i = 0; i < num; i++) {
		struct cmucal_pll_table *t = &pll_table[pll->rate_count + i];

		*t = pll->rate_table[top];
		t->rate = extra[i].rate * 1000;
		t->mdiv = extra[i].mdiv;
		t->sdiv = 0;
		params[i] = pll->rate_count + i;
		lut[i].rate = extra[i].rate;
		lut[i].params = &params[i];
	}
	pll->rate_table = pll_table;
	pll->rate_count += num;
	vclk->lut = lut;
	vclk->num_rates += num;
	vclk->max_freq = extra[0].rate;

	for (i = 0; i < 6; i++)
		((u32 *)&map[idx])[i] = sram_read((u32 *)sram_fvmap_base + 6 * idx + i);
	fv = sram_fvmap_base + map[idx].o_ratevolt;
	copy = fvmap_base + map[idx].o_ratevolt;
	for (i = 0; i < lv; i++) {
		copy->table[i].rate = sram_read(&fv->table[i].rate);
		copy->table[i].volt = sram_read(&fv->table[i].volt);
		pr_info("insomniac: %s level %d: %u kHz %u uV\n", vclk->name, i,
			copy->table[i].rate, copy->table[i].volt);
	}

	return 0;
err:
	kfree(lut);
	kfree(params);
	kfree(pll_table);

	return lv;
}

/* raw copy of the table for analysis */
ssize_t fvmap_dump(char *buf, loff_t off, size_t count)
{
	if (!sram_fvmap_base)
		return -ENODEV;
	if (off >= FVMAP_SIZE)
		return 0;
	count = min_t(size_t, count, FVMAP_SIZE - off);
	memcpy_fromio(buf, sram_fvmap_base + off, count);

	return count;
}

/*
 * Frequency that the PLL behind a clock is set to right now, in kHz. This
 * doesn't use ra_recalc_rate(): that counts in Hz with 32 bits, and the PLL of
 * the RAM can run faster than 4.29 GHz.
 */
unsigned int fvmap_read_pll(unsigned int id)
{
	struct vclk *vclk = cmucal_get_node(id);
	unsigned int con0, m, p, s;
	struct cmucal_clk *clk;
	struct cmucal_pll *pll;
	int i;

	if (!vclk || !vclk->list)
		return 0;

	for (i = 0; i < vclk->num_list; i++) {
		if (vclk->list[i] == EMPTY_CLK_ID || !IS_PLL(vclk->list[i]))
			continue;

		clk = cmucal_get_node(vclk->list[i]);
		if (!clk || !clk->pll_con0)
			return 0;
		pll = to_pll_clk(clk);
		if (!is_normal_pll(pll) || !ra_is_pll_enabled(clk))
			return ra_recalc_rate(vclk->list[i]) / 1000;

		con0 = readl(clk->pll_con0);
		m = (con0 >> pll->m_shift) & (BIT(pll->m_width) - 1);
		p = (con0 >> pll->p_shift) & (BIT(pll->p_width) - 1);
		s = (con0 >> pll->s_shift) & (BIT(pll->s_width) - 1);
		return p ? 26000 * m / (p << s) : 0;
	}

	return 0;
}

static void check_percent_margin(struct rate_volt_header *head, unsigned int num_of_lv)
{
	int org_volt;
	int percent_volt;
	int i;

	if (!volt_offset_percent)
		return;

	for (i = 0; i < num_of_lv; i++) {
		org_volt = head->table[i].volt;
		percent_volt = org_volt * volt_offset_percent / 100;
		head->table[i].volt = org_volt + rounddown(percent_volt, STEP_UV);
	}
}

static void fvmap_copy_from_sram(void __iomem *map_base, void __iomem *sram_base)
{
	volatile struct fvmap_header *fvmap_header, *header;
	struct rate_volt_header *old, *new;
	struct clocks *clks;
	struct pll_header *plls;
	struct vclk *vclk;
	struct cmucal_clk *clk_node;
	unsigned int paddr_offset, fvaddr_offset;
	int size, margin;
	int i, j;

	fvmap_header = map_base;
	header = sram_base;

	size = cmucal_get_list_size(ACPM_VCLK_TYPE);

	for (i = 0; i < size; i++) {
		/* load fvmap info */
		fvmap_header[i].dvfs_type = header[i].dvfs_type;
		fvmap_header[i].num_of_lv = header[i].num_of_lv;
		fvmap_header[i].num_of_members = header[i].num_of_members;
		fvmap_header[i].num_of_pll = header[i].num_of_pll;
		fvmap_header[i].num_of_mux = header[i].num_of_mux;
		fvmap_header[i].num_of_div = header[i].num_of_div;
		fvmap_header[i].gearratio = header[i].gearratio;
		fvmap_header[i].init_lv = header[i].init_lv;
		fvmap_header[i].num_of_gate = header[i].num_of_gate;
		fvmap_header[i].reserved[0] = header[i].reserved[0];
		fvmap_header[i].reserved[1] = header[i].reserved[1];
		fvmap_header[i].block_addr[0] = header[i].block_addr[0];
		fvmap_header[i].block_addr[1] = header[i].block_addr[1];
		fvmap_header[i].block_addr[2] = header[i].block_addr[2];
		fvmap_header[i].o_members = header[i].o_members;
		fvmap_header[i].o_ratevolt = header[i].o_ratevolt;
		fvmap_header[i].o_tables = header[i].o_tables;

		vclk = cmucal_get_node(ACPM_VCLK_TYPE | i);
		if (vclk == NULL)
			continue;
		pr_info("dvfs_type : %s - id : %x\n",
			vclk->name, fvmap_header[i].dvfs_type);
		pr_info("  num_of_lv      : %d\n", fvmap_header[i].num_of_lv);
		pr_info("  num_of_members : %d\n", fvmap_header[i].num_of_members);

		old = sram_base + fvmap_header[i].o_ratevolt;
		new = map_base + fvmap_header[i].o_ratevolt;

		check_percent_margin(old, fvmap_header[i].num_of_lv);

		margin = init_margin_table[vclk->margin_id];
		if (margin)
			cal_dfs_set_volt_margin(i | ACPM_VCLK_TYPE, margin);

		for (j = 0; j < fvmap_header[i].num_of_lv; j++) {
			new->table[j].rate = old->table[j].rate;
			new->table[j].volt = old->table[j].volt;
			pr_info("  lv : [%7d], volt = %d uV (%d %%) \n",
				new->table[j].rate, new->table[j].volt,
				volt_offset_percent);
		}

		for (j = 0; j < fvmap_header[i].num_of_pll; j++) {
			clks = sram_base + fvmap_header[i].o_members;
			plls = sram_base + clks->addr[j];
			clk_node = cmucal_get_node(vclk->list[j]);
			if (clk_node == NULL)
				continue;
			paddr_offset = clk_node->paddr & 0xFFFF;
			fvaddr_offset = plls->addr & 0xFFFF;
			if (paddr_offset == fvaddr_offset)
				continue;

			clk_node->paddr += fvaddr_offset - paddr_offset;
			clk_node->pll_con0 += fvaddr_offset - paddr_offset;
			if (clk_node->pll_con1)
				clk_node->pll_con1 += fvaddr_offset - paddr_offset;
		}
	}
}

int fvmap_init(void __iomem *sram_base)
{
	void __iomem *map_base;
	int ret;

	map_base = kzalloc(FVMAP_SIZE, GFP_KERNEL);

	fvmap_base = map_base;
	sram_fvmap_base = sram_base;
	pr_info("%s:fvmap initialize %p\n", __func__, sram_base);
	fvmap_copy_from_sram(map_base, sram_base);

	ret = fvmap_extend(ACPM_DVFS_G3D, gpu_extra, ARRAY_SIZE(gpu_extra));
	if (ret)
		pr_err("insomniac: no extra GPU speeds (%d)\n", ret);

	return 0;
}
