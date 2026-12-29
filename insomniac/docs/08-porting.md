# 08 Porting to other Exynos 9610 and 9611 devices

Both chips share one kernel source (`exynos9610`) and the same kind of power firmware. So the method should carry over. **The numbers have to be checked on each device**: another bootloader can place the tables elsewhere, and other RAM chips have other timings.

| | Devices I found listed |
|---|---|
| Exynos 9611 | Galaxy A50s, A51, F41, M21, M21s, M30s, M31, M31s, XCover Pro, Tab S6 Lite 2020 (Wi-Fi and LTE) |
| Exynos 9610 | Galaxy A50, Motorola One Vision, Motorola One Action. Some sources call the Motorolas' chip 9609 |

**None of them has been tried except the SM-P610.** Some points to look at first:

* Budget phones may have **UFS and LPDDR4X from other makers**, or slower RAM steps. Look at the table before you believe any number in here.
* The mainboard, the power chip and the cooling are different. A phone gets hot faster than a tablet.
* You need an unlocked bootloader, root, a kernel source that boots, and a way back that you have tried.

## 1. Dump

Build your device's **stock** kernel, boot it, and build the lab modules against it ([07](07-building.md#lab-modules)). Then:

```
adb push insomniac_fw.ko fwdump.sh /data/local/tmp/
adb shell "su -c 'sh /data/local/tmp/fwdump.sh'"
adb pull /data/local/tmp/p610_fw.tar
```

This only reads. You get `acpm.bin` (the firmware's SRAM) and `ect.bin` (the bootloader's parameters).

Before you load the module, compare these with your device tree and source, and change them in `insomniac_fw.c` if they differ: `ACPM_SIZE` (second `reg` of `acpm_ipc`), `ACPM_FIRST` (`dump-base` minus the start of the SRAM), and `ECT_VA` (`ect_parser.c`). The first attempt here crashed the tablet because of the last one, see [09](09-mistakes-and-open-questions.md).

**Don't upload these dumps.** They are Samsung's firmware.

## 2. Compare

```
python3 -I insomniac/analysis/fvmap.py acpm.bin
python3 -I insomniac/analysis/tim.py ect.bin acpm.bin
```

| Look for | On the SM-P610 | If yours differs |
|---|---|---|
| speed table | `0x12400`, and the pointer to it at `0x123c8` | The base is `fvmap_offset` (device tree) + the SRAM's start. Change `B` in `fvmap.py`, `FVMAP` in the kernel |
| RAM: PLL word, rate, voltage of the first row | `0x1250c`, `0x125cc`, `0x125d0` | from the lists that `fvmap.py` prints |
| first PLL word | `0x01e30300`, 2093 MHz | another fastest speed: change `STOCK_M`, `STOCK_KHZ`, and check the formulas again |
| RAM timing directory | `0x130f0`: `0xac2`, `0x1a0`, 18, 11 | search the dump for the ECT's timing words. `tim.py` shows where they are |
| PHY's word | `0x13548`, top 12 bits = MHz | find it, to be sure that you **don't** write to it |
| roads to the RAM | row at `0x12568`, `PLL_MMC` settings at `0x12540`, INT's 533 MHz row at `0x1266c` | read [10](10-roads-to-the-ram.md). `road_known()` in `insomniac_road.c` refuses anything else |
| unused space for GPU rows | zeros from `0x139c0` to `0x13bff` | find another free place, or replace the slowest rows |
| GPU table | 11 rows, one PLL, nothing else | see below |

## 3. RAM timings

```
python3 -I insomniac/analysis/fit.py acpm.bin
```

This finds the times behind each field. **If the formulas don't give your own stock words bit by bit, don't use them.** Fix them first. Change `F` in the script if your RAM has other speeds. `ram_stock[]` in `insomniac_ram.c` must be your own first row.

## 4. Test on the PC

```
insomniac/tests/run.sh acpm.bin
```

All lines must say `ok`, and `wrong` and `different` must be 0. With other offsets, `gpu_switches.py`, `emu_ram.py` and `emu_gpu.py` need the addresses of the firmware's switch routines: `0xe49c` for the RAM and `0xdc98` for the GPU here. Search your dump for the same instructions with `thumbdis.py`.

## 5. Bring the code over

These files are the whole change. Take the commits after the first one, `git format-patch` works well for it:

| | |
|---|---|
| `drivers/soc/samsung/insomniac.c`, `insomniac_ram.c`, `insomniac_road.c`, `include/soc/samsung/insomniac.h` | new files: voltages, HeatGuard, control files, RAM, roads to the RAM |
| `drivers/soc/samsung/cal-if/fvmap.c`, `fvmap.h`, `ra.c`, `ra.h` | reading and writing the firmware's table, GPU rows |
| `drivers/cpufreq/exynos-acme.c`, `exynos-acme.h`, `kernel/sched/ems/energy.c` | CPU steps |
| `drivers/gpu/arm/exynos/` | GPU steps, limits, measurement |
| `drivers/thermal/samsung/exynos_tmu.c`, `drivers/thermal/gpu_cooling.c` | limits for HeatGuard |
| `drivers/devfreq/exynos/exynos-devfreq.c`, `security/selinux/hooks.c` | voltage file for the RAM, access for monitoring apps |

An older vendor kernel can have another Mali driver without the `gpex_` files. Then the GPU part has to be written anew, and the rest still works.

Choose for your device:

* **GPU voltages** (`gpu_extra[]` in `fvmap.c`): continue your own table's slope. 1200 MHz is the PLL's end.
* **CPU limits**: `exynos-acme.c` takes the stock limit from your device tree. `insomniac_tmu_limits()` in `exynos_tmu.c` has the 2054 MHz of the small cores in it.
* **HeatGuard's limit.** 100 °C is a choice for a tablet with a big metal back. Begin lower on a phone (`HEAT_LIMIT`).
* **`BOOT_M` and `BOOT_UV`** in `insomniac_ram.c`: set `BOOT_M` to `STOCK_M` until your own climb is done, so that nothing happens after the start. The same goes for `BOOT_MHZ` in `insomniac_road.c`: `STOCK_MHZ` first.

**What the code does by itself:** if the RAM table isn't the analysed one, `ram_top` and `ram_boot` don't appear, and `dmesg | grep insomniac` says `unknown RAM table` with the values it found. If the GPU's table looks different, the GPU keeps its stock steps. So a wrong guess costs a feature, not the device. This can't catch everything. A table that *looks* the same with other RAM chips would pass.

## 6. First overclock, one thing at a time

1. Check that everything works at stock, and run `ramcheck` for a baseline.
2. `ramclimb.sh`. It logs each step to storage before trying it. If the device freezes, the last line of `ramclimb.txt` tells you where.
3. If the very first step freezes, use the lab module and `ramfind.sh` instead. It changes voltage, timings, clock and PHY number separately. That is how the PHY's number was found.
4. Then real load: a 3D benchmark for the GPU, `rambw.sh` to see that the RAM is really faster.
5. Only then set `ram_boot`.

A frozen device restarts by itself after a while (watchdog) or by holding Volume Down + Power. All of this lives in SRAM and is gone after a restart.

**Back up your data before.** Wrong bits in RAM end up in files.

## Older and newer Exynos

The idea should be worth a try wherever ACPM sets the clocks and Linux can write to its SRAM. Only the table format, addresses and timing words differ. Nothing here says that it works there. On the Exynos 8895 and 9810 nobody has looked yet, and some chips may protect the SRAM.

If you port it, please open an issue with your device, bootloader version, the table's values and the results.
