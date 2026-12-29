/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Insomniac kernel for the Galaxy Tab S6 Lite (Exynos 9611): voltage control,
 * HeatGuard and measurement of real clocks.
 */
#ifndef __SOC_SAMSUNG_INSOMNIAC_H
#define __SOC_SAMSUNG_INSOMNIAC_H

#include <linux/types.h>

struct device;
struct kobject;

/* drivers/soc/samsung/insomniac.c */
extern void insomniac_heat_kick(void);
extern ssize_t insomniac_volt_show(unsigned int cal_id, char *buf);
extern ssize_t insomniac_volt_store(unsigned int cal_id, const char *buf, size_t count);
extern int insomniac_volt_file(struct device *dev);

/* drivers/soc/samsung/insomniac_ram.c */
extern int insomniac_ram_init(struct kobject *kobj);
extern bool insomniac_last_run_crashed(void);

/* drivers/soc/samsung/insomniac_road.c */
extern int insomniac_road_init(struct kobject *kobj);

/* drivers/thermal/gpu_cooling.c */
extern void gpu_cooling_replace_top(unsigned int khz);

/* drivers/gpu/arm/exynos/frontend/gpex_insomniac.c */
extern int insomniac_gpu_clock(int level);
extern int insomniac_gpu_levels(void);
extern int insomniac_gpu_cur(void);
extern int insomniac_gpu_cap(int khz);
extern int insomniac_gpu_measure(unsigned int *set, unsigned int *pll, unsigned int *real);
extern int insomniac_gpu_replace_top(unsigned int khz, unsigned int uV);

#endif
