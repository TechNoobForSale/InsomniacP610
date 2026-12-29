# 05 RAM

**2093 → 2249 MHz (LPDDR4X-4186 → 4498), real, without a wrong bit in the tests.**

## Where the limit was

There are kernels for other Exynos phones with "faster RAM" that is only a name: the kernel's table has a new number, the firmware doesn't know it and stays where it was. So the question was where the firmware gets the RAM's clock from. The answer is in [03](03-power-firmware.md): from its SRAM, on every switch, and Linux can write there.

The RAM's clock is 26 MHz × M / 3 / 2. Stock is M = 483. One more is 4.33 MHz more.

But a clock alone isn't enough. A RAM controller counts waiting times in **clock cycles**, while the RAM chips need them in **nanoseconds**. A faster clock with the same counts makes every wait shorter than the chips need. So the timings have to follow.

## The timing words

Each speed has 18 words of 32 bits. The table has 11 speeds, and that makes the riddle solvable: each field was compared over all speeds, and a program looked for a time *t* with

> field = ceil(t × MHz / 4000)      (the controller counts four RAM clocks as one)

[`fit.py`](../analysis/fit.py) does that. With these formulas you get **Samsung's own words for 2093 MHz, bit by bit**. That is the check that they are right:

| Word | Bits | Formula, with c(t) = ceil(t ns × MHz / 4000) |
|---|---|---|
| 0 | | c(20) |
| 3 | 15:8, 7:0 | c(157.5), c(90) |
| 4 | 23:20, 19:16, 15:8, 7:0 | c(10), c(18), c(42), c(40) |
| 5 | 31:24, 23:16, 15:8, 7:0 | c(140), c(280), c(72.5), c(84) |
| 7 | 15:8 | c(40) |
| 10 | 7:0 | read latency. Constant above 2002 MHz |
| 12 | 31:24, 23:16, 15:8, 7:0 | c(287.5) + 1, c(30), c(15), c(7.5) |
| 13 | 15:12, 11:4, 3:0 | 7.5 ns and 25 ns, counted in single RAM clocks, and a fixed 8 |
| the others | | the same from 2002 MHz up |

The times look like the ones in the LPDDR4 standard: 18 ns row to column, 42 ns row active, 280 and 140 ns refresh, 7.5 ns read to precharge. Those names are a reading of the numbers. The formulas don't depend on it.

The code is `ram_timing()` in `drivers/soc/samsung/insomniac_ram.c`.

## The one register

The first try set everything for 2132 MHz: clock, voltage, timings, and the PHY's word, which has the RAM speed in MHz in its top 12 bits. **The tablet froze at once**, all cores dead, until the watchdog restarted it.

So the lab module got a mode that changes **one thing at a time**, and wrote each step to storage before trying it:

| Changed | Result |
|---|---|
| nothing (2093) | clean |
| only the voltage | clean |
| only the timings, for 2132 | clean |
| slower clock, 2080, with everything else stock | clean |
| clock in the smallest steps, 2097 to 2132 | **all clean** |
| **only the PHY's number, 2093 → 2132, clock still at stock** | **freezes at once** |

There it is. **The clock was never the problem.** The PHY's number at `0x13548` (stock `0x82da1f80`, `0x82d` = 2093) must stay as it is.

A likely explanation, not a proven one: the bootloader trains the PHY's delays for 2093 MHz and stores the results. After a switch, the PHY uses that number to relate its delays to the training. Another number means wrong delays, and nothing can be read any more. With the stock number, the delays simply stay as trained, and they still fit at 7.5 % more speed.

## The climb

About 81 GB written and checked at each step, with patterns that change every bit, on all cores:

| MHz | mV | Wrong bits | | MHz | mV | Wrong bits |
|---|---|---|---|---|---|---|
| 2132 | 775 | 0 | | 2201 | 806.25 | 0 |
| 2141 | 781.25 | 0 | | 2210 | 812.5 | 0 |
| 2149 | 787.5 | 0 | | 2219 | 812.5 | 0 |
| 2158 | 793.75 | 0 | | 2227 | 818.75 | 0 |
| 2167 | 793.75 | 0 | | 2236 | 825 | 0 |
| 2175 | 800 | 0 | | 2245 | 825 | 0 |
| 2184 | 800 | 0 | | **2249** | **831.25** | **0** |
| 2193 | 806.25 | 0 | | | | |

It ends at 2249 because the **clock generator's** range ends there: 4500 MHz in Samsung's PLL limits, at twice the RAM's clock. The RAM itself hasn't shown its limit.

The voltages were chosen on the safe side, not searched for. 2249 MHz also starts and runs at **800 mV in first use. Longer testing is still open**, so the kernel's default stays at 831.25.

## What it brings

[`rambw`](../tools/rambw.c) at 2093 and at 2249 MHz, big cores held at 2080 MHz in both cases:

| | Stock | 2249 MHz | |
|---|---|---|---|
| **Copy, 8 cores** | 6.82 GB/s | **7.34 GB/s** | **+7.5 %** |
| Write, 8 cores | 13.85 | 14.73 | +6.3 % |
| Read, 8 cores | 14.70 | 15.20 | +3.4 % |
| Copy, 4 big cores | 5.99 | 6.26 | +4.5 % |
| Copy, 1 big core | 5.03 | 5.19 | +3.2 % |
| Read, 4 big cores | 10.73 | 11.07 | +3.2 % |
| Write, 4 big cores | 11.95 | 12.25 | +2.5 % |
| Delay of one access | 153.6 ns | 150.9 ns | -1.8 % |

* **Copying gets the whole 7.5 % of the clock.** This is the best proof that it is real: a changed name can't move more bytes.
* The delay hardly changes, because most of it is nanoseconds inside the RAM chips and the way through the chip.
* 3DMark Wild Life doesn't get faster (within the margin of error of 1008 points). It is limited by the GPU cores.
* These numbers are from version 0.2, with the CPU's and the GPU's roads to the RAM still at 800 MHz. Since 1.1.0 they run at 936, which brings more on top: [10](10-roads-to-the-ram.md).
* Forcing INT to its highest speed changed nothing for the CPU. It isn't on the CPU's way to the RAM.

## In the kernel

`ram_top` replaces the PLL word, rate, voltage and timings of the fastest speed. While it writes, the RAM is held at 1539 MHz, so the row is never in use.

* **After the start:** the RAM starts at stock. 90 seconds later the kernel sets `ram_boot`.
* **After a crash:** the bootloader leaves the reason of the last restart. If it was a crash, a freeze or a watchdog, `ram_boot` is skipped until the next ordinary restart. A bad setting can't make an endless loop.
* **Deep sleep:** the RAM goes to stock before and is set again after. The firmware starts the RAM from level 0 on its own after deep sleep, and it should find what the bootloader trained.
* **Unknown tables:** if the SRAM doesn't look exactly like the one that was analysed, `ram_top` doesn't exist, and the kernel log has a line with `unknown RAM table`.

### A trap for your own code

The PLL runs at twice the RAM's clock. Above 2147 MHz, that is more than 4,294,967,295 Hz, and **a 32-bit number in Hz overflows**. Samsung's functions calculate that way. The first version reported 101 MHz, and then even believed that the RAM was slow enough to change its table. `fvmap_read_pll()` calculates in kHz.
