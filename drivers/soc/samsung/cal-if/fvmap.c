#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/slab.h>
#include <linux/io.h>
#include <linux/debugfs.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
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

/* frequency that the PLL behind a clock is set to right now, in kHz */
unsigned int fvmap_read_pll(unsigned int id)
{
	struct vclk *vclk = cmucal_get_node(id);
	int i;

	if (!vclk || !vclk->list)
		return 0;

	for (i = 0; i < vclk->num_list; i++)
		if (vclk->list[i] != EMPTY_CLK_ID && IS_PLL(vclk->list[i]))
			return ra_recalc_rate(vclk->list[i]) / 1000;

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

	map_base = kzalloc(FVMAP_SIZE, GFP_KERNEL);

	fvmap_base = map_base;
	sram_fvmap_base = sram_base;
	pr_info("%s:fvmap initialize %p\n", __func__, sram_base);
	fvmap_copy_from_sram(map_base, sram_base);

	return 0;
}
