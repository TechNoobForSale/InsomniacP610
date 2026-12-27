/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Controller timings of the fastest RAM speed. The formulas were recovered
 * from the 11 sets that the bootloader leaves in the power firmware's SRAM.
 * They give the stock set for 2093 MHz bit by bit, and the one for 2002 MHz
 * except for the read latency words 10 and 11, which stay at 2093's values.
 */
#ifndef RAM_TIMING_H
#define RAM_TIMING_H

#define RAM_WORDS	18

static const u32 ram_stock[RAM_WORDS] = {
	0x0000000b, 0x00510041, 0x000cb200, 0x00005330, 0x006a1615, 0x4a93262c,
	0x00108328, 0x20281512, 0x08031c08, 0x00860b0b, 0x0f84083b, 0x00111441,
	0x98100804, 0x00010358, 0x240ce24e, 0x0003f7a0, 0x03000300, 0x00000043,
};

/* ns10: tenths of a nanosecond. The controller counts four RAM clocks as one. */
static inline u32 cyc4(u32 ns10, u32 khz)
{
	return (ns10 * (khz / 1000) + 39999) / 40000;
}

/* the same, counted in single RAM clocks */
static inline u32 cyc1(u32 ns10, u32 khz)
{
	return (ns10 * (khz / 1000) + 9999) / 10000;
}

/* @lat: extra controller clocks before read data is taken over (0 = stock) */
static inline void ram_timing(u32 khz, u32 lat, u32 *w)
{
	int i;

	for (i = 0; i < RAM_WORDS; i++)
		w[i] = ram_stock[i];

	w[0] = cyc4(200, khz);
	w[3] = cyc4(1575, khz) << 8 | cyc4(900, khz);
	w[4] = cyc4(100, khz) << 20 | cyc4(180, khz) << 16 |
		cyc4(420, khz) << 8 | cyc4(400, khz);
	w[5] = cyc4(1400, khz) << 24 | cyc4(2800, khz) << 16 |
		cyc4(725, khz) << 8 | cyc4(840, khz);
	w[7] = (w[7] & ~0xff00) | cyc4(400, khz) << 8;
	w[10] += lat;
	w[12] = (cyc4(2875, khz) + 1) << 24 | cyc4(300, khz) << 16 |
		cyc4(150, khz) << 8 | cyc4(75, khz);
	w[13] = cyc1(75, khz) << 12 | cyc1(250, khz) << 4 | 8;
}

/* the PHY gets the speed in MHz in the upper 12 bits */
static inline u32 ram_phy_word(u32 khz)
{
	return (khz / 1000) << 20 | 0xa1f80;
}
#endif
