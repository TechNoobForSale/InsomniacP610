# InsomniacP610

**Kernel for the Samsung Galaxy Tab S6 Lite 2020 (SM-P610, Exynos 9611) with a real CPU, GPU, RAM and bus overclock, voltage control and a 100 °C heat guard. With everything needed to port it to other Exynos 9610 and 9611 devices.**

| | Stock | Insomniac 1.1.0 | Measured |
|---|---|---|---|
| **RAM** (LPDDR4X) | 2093 MHz | **2249 MHz** | copy +7.5 %, write +6.3 %, read +3.4 %, about 81 GB checked at each step without an error |
| **Roads to the RAM** (CCI-550 for the CPU, crossbar for the GPU) | 800 MHz | **936 MHz** | big cores write +9.4 %, GPU writes +6.0 %, reads +2.8 to 3.8 %, delay -2.3 % |
| **GPU** (Mali-G72 MP3) | 1053 MHz | **1105, 1150 and 1196 MHz** | all three real within 0.01 %. 3DMark Wild Life 901 → 982 → 1008 (+11.9 %) |
| **Big cores** (4x A73) | 2314 MHz | 2496, 2600 and 2704 MHz unlocked | 2496 confirmed at a real 2486 MHz. The other two haven't been tried |
| **Small cores** (4x A53) | 1742 MHz | 1846, 1950 and 2054 MHz unlocked | not tried yet |
| **Voltages** | fixed | CPU, GPU and RAM, per speed | in [hKtweaks](https://github.com/corsicanu/hKtweaks) |
| **Heat** | slows down from 76 °C, turns cores off at 96 °C | HeatGuard at **100 °C**, one speed step at a time | |

The RAM part is the unusual one. I found no public RAM overclock for this chip. It turned out to need two things: timings that follow the clock, and **one register that must not follow it**. [Here is the story](insomniac/docs/05-ram.md).

> **Tested on one tablet.** Every chip is different. An overclock that is stable on mine can crash yours or corrupt data. Nothing here comes with a warranty.

## Read this first

* **SM-P610 with LineageOS 23.2 only.** The LTE model (SM-P615) shares most of the source but hasn't been tested. The Tab S6 Lite 2022 and 2024 have other chips.
* **Never flash a bootloader older than yours and never relock the bootloader** with this installed.
* **hKtweaks shows the RAM as 2093 MHz. That is only the name of the step.** It runs at 2249, see [why](insomniac/docs/02-install-and-use.md#hktweaks-says-2093-mhz). hKtweaks also **can't set the RAM speed**. That needs a [shell command](insomniac/docs/02-install-and-use.md#ram).
* The CPU and the GPU start at their stock limits. You raise them yourself. The RAM and its roads start at stock and go to 2249 and 936 MHz about 90 seconds after the kernel's start, but not after a crash.

## Contents

| | |
|---|---|
| [01 The device](insomniac/docs/01-device.md) | hardware, stock speeds and voltages |
| [**02 Install and use**](insomniac/docs/02-install-and-use.md) | flashing, way back, hKtweaks, shell commands, all control files |
| [**03 The power firmware**](insomniac/docs/03-power-firmware.md) | who really sets the clocks, memory map, how a speed change works |
| [04 CPU and GPU](insomniac/docs/04-cpu-and-gpu.md) | hidden CPU steps, three new GPU steps |
| [**05 RAM**](insomniac/docs/05-ram.md) | how the overclock works, what froze it, timing formulas, all results |
| [06 Heat](insomniac/docs/06-heat.md) | Samsung's limits, HeatGuard |
| [07 Building](insomniac/docs/07-building.md) | kernel, boot image, tools |
| [**08 Porting**](insomniac/docs/08-porting.md) | other Exynos 9610 and 9611 devices, step by step |
| [09 Mistakes and open questions](insomniac/docs/09-mistakes-and-open-questions.md) | |
| [**10 The roads to the RAM**](insomniac/docs/10-roads-to-the-ram.md) | the clocks between CPU, GPU and RAM, and how to raise them |
| [tools](insomniac/tools/), [analysis](insomniac/analysis/), [tests](insomniac/tests/) | test programs for the device, scripts for the firmware, offline tests |

This repository is the complete kernel source. The first commit is the unchanged LineageOS tree, everything after it is ours: [compare](../../compare/eed1ea0099978850545eab02ad9691ad434fac35...main).

## The short version

1. The kernel doesn't set these clocks. A small processor with its own firmware (**ACPM**) does, from a table in its SRAM that Linux can read **and write**.
2. The CPU's extra steps were in that table all along. Samsung's kernel just didn't offer them.
3. The GPU's extra steps are new rows. The table had no room, so a copy with three more rows sits in unused SRAM and the firmware is pointed to it.
4. For the RAM, the firmware loads the clock, the voltage and 18 timing words of a speed on every switch. We replace those of the fastest speed. The timings were turned into formulas that give Samsung's own values bit by bit.
5. **The PHY has a register with the RAM speed in MHz. Raising it, which looks right, freezes the device at once, even at the stock clock.** With the stock number, the RAM goes from 2093 to 2249 MHz without a single wrong bit.
6. 2249 MHz is where the clock generator's specified range ends (4500 MHz, twice the RAM clock). The RAM itself never failed.
7. The CPU and the GPU have their own clocks on the way to the RAM, which no RAM overclock moves. They sit in the same firmware row and can take a faster source. [More](insomniac/docs/10-roads-to-the-ram.md).
8. Every clock is read back from hardware registers and checked with counted work, so none of it is a fake number.

## What isn't here

No firmware dumps and nothing copied out of them except numbers: `acpm.bin` and `ect.bin` belong to Samsung. The [dump tool](insomniac/tools/lab/) makes them from your own device.

## Credits

* [LineageOS](https://github.com/LineageOS/android_kernel_samsung_gta4xl) and the maintainers of the gta4xl device trees for the kernel this is based on, and Samsung for publishing its source.
* [corsicanu and the hKtweaks contributors](https://github.com/corsicanu/hKtweaks), [topjohnwu](https://github.com/topjohnwu/Magisk) and the Magisk contributors.
* The [Unicorn](https://github.com/unicorn-engine/unicorn) and [Capstone](https://github.com/capstone-engine/capstone) projects, which made it possible to run the firmware's own code on a PC before trusting a tablet to it.
* **TechNoobForSale** for the idea, the direction and all testing on the tablet. Analysis, code and write-up made together with Claude (Anthropic).

License: [GPL-2.0](COPYING), like the Linux kernel.
