# 04 CPU and GPU

## CPU: steps that were there all along

The firmware's table has 20 speeds for the big cores and 16 for the small ones. Samsung's driver cuts the list at 2314 and 1742 MHz. `drivers/cpufreq/exynos-acme.c` now offers all of them:

* **It still starts at the stock limit.** `policy->max` begins at 2314 and 1742 MHz, and an app raises it.
* The scheduler's view of how strong the cores are (`cpuinfo` capacity, energy table) stays at the stock maximum. Without that, the small and big cores would be compared wrongly. `kernel/sched/ems/energy.c` needed the matching fix, because it calculated with the highest speed of the list.
* The device tree has a table with the minimum RAM speed for each big-core speed (2210 MHz and up ask for the fastest RAM). It ends at the stock limit, so faster steps take over its first row.
* The stock driver crashes the kernel on purpose (`BUG_ON`) if the firmware didn't take a speed. Now it prints a line and goes on from the real speed.

**The voltages of the three big steps are flat.** 2496, 2600 and 2704 MHz all have 1181.25 mV on this tablet, the same as 2314. That is Samsung's own table. Samsung doesn't use those steps on this tablet, so the value may be too low for your chip, and this kernel doesn't go above it.

Measured with [`cpuclock`](../tools/cpuclock.c), which counts work of known length against a clock:

| Set | Measured |
|---|---|
| 1742 | about 1731 |
| 2314 | 2305 |
| 2496 | 2478 to 2486 |

The missing 0.4 to 0.7 % are interrupts and other work on the core.

## Restart and sleep with a raised minimum

Before a restart or deep sleep, `__exynos_cpufreq_suspend()` waits in a loop until the clusters have come down to a low speed. Samsung's loop has no end. With the performance governor or a minimum above that speed, the request is ignored and the tablet hangs until the watchdog restarts it, with "Hardlockup" in `/proc/last_kmsg`. Since 1.0.2, the driver lowers the clock past both, gives up after ten tries, and goes back to the old speed after sleep. The loop is in the original driver, so other Exynos devices with this file (`exynos-acme.c`) are worth a look.

## GPU: three new steps

There are no hidden steps here. The fastest row of the table is Samsung's 1053 MHz. The clock generator goes to 1200 MHz according to Samsung's own PLL limits, in steps of 6.5 MHz.

| MHz | PLL (M / P / S) | mV | |
|---|---|---|---|
| 1196 | 184 / 4 / 0 | 1093.75 | new |
| 1150.5 | 177 / 4 / 0 | 1043.75 | new |
| 1105 | 170 / 4 / 0 | 1000 | new |
| 1053 | 162 / 4 / 0 | 950 | stock maximum |

The new voltages continue the slope between 949 and 1053 MHz, where Samsung goes up by about 0.9 mV per MHz.

### How a row is added to a full table

The next clock's data starts right behind the GPU's, so nothing fits there. `fvmap_extend()` in `drivers/soc/samsung/cal-if/fvmap.c` does this once during the start, before anything uses the GPU:

1. Check that the table looks exactly as expected, and that the target area is really all zeros.
2. Build a copy of the GPU's four lists (members, PLL, rates with voltages, levels) with three more rows, and write it to unused SRAM at `0x139c0`.
3. Read it back.
4. Change the header in an order that leaves a **valid** table after every single write. The firmware could look at it at any moment.

The new PLL rows go to the *end* of the PLL list, so that every old row keeps its number.

If any check fails, nothing is written and the GPU keeps its stock steps.

### What the driver needed

`gpexbe_devicetree.c` adds the same rows to the driver's table, with the RAM and CPU requests of 1053 MHz. The GPU goes to a new step when it is busy for more than 97 % of the time. It starts limited to 1053 MHz.

### Results

3DMark Wild Life, one run each:

| GPU | mV | Score | fps | |
|---|---|---|---|---|
| 1053 | 950 | 901 | 5.40 | |
| 1150.5 | 1043.75 | 982 | 5.88 | +9.0 % for +9.3 % clock |
| 1196 | 1093.75 | 1008 | 6.04 | +11.9 % for +13.6 % clock |

Those two fast runs were made with version 0.1, which *replaced* the 1053 step instead of adding a row. The kernel's own rows run through the same firmware routine with the same PLL values, voltages and results, see the [tests](../tests/).

The real clock of the kernel's rows, from the chip's own frequency counter, with the GPU powered but idle:

| Step | Measured |
|---|---|
| 1053 | 1052.998 |
| 1105 | 1104.999 |
| 1150.5 | 1150.500 |
| 1196 | 1195.998 |

### Governors

The driver has six. An app can choose one by name in `/sys/kernel/gpu/gpu_governor` or by number in `/sys/devices/platform/11500000.mali/dvfs_governor`. hKtweaks writes numbers, and they are fixed in the app:

| Number | hKtweaks means | LineageOS and 1.0.0 | since 1.0.1 |
|---|---|---|---|
| 0 | Default | Default | Default |
| 1 | Interactive | Interactive | Interactive |
| 2 | Static | **Joint** | Static |
| 3 | Booster | **Static** | Booster |
| 4 | | Booster | Joint |
| 5 | | Dynamic | Dynamic |

Static also had a way to get stuck. It walks from step to step and turns around when it is *exactly* at the minimum or maximum. LineageOS sets a minimum of 764 MHz (`EXPENSIVE_RENDERING` in its `powerhint.json`) while the screen has expensive effects. If that arrives while Static is on its way down, the next step is always one below the minimum: the driver raises the clock back to 764, Static tries 683 again, and so on, at any load. Now it turns around when it is at the limit *or past it*.

[`tests/governors.c`](../tests/governors.c) runs the driver's governors on a PC, with full and light load and with that minimum.

## Voltages

hKtweaks reads and writes `volt_table` files. Ours go to the firmware's table directly, so there is only one truth. Limits: 200 mV below stock at most, and never above the clock's highest stock voltage. The two fast GPU steps bring their own higher maximum.

The [`voltcheck.sh`](../tools/voltcheck.sh) script lowers one speed by 25 mV and reads the power chip before and after. Nobody has run it on the tablet yet.
