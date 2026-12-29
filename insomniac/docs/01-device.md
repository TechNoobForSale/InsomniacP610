# 01 The device

Samsung Galaxy Tab S6 Lite 2020, Wi-Fi: **SM-P610**, codename `gta4xlwifi`. The LTE model is the SM-P615, `gta4xl`.

| | |
|---|---|
| Chip | Exynos 9611, 10 nm: 4x Cortex-A73 (`policy4`) + 4x Cortex-A53 (`policy0`), Mali-G72 MP3 |
| RAM | 4 GB LPDDR4X from Samsung |
| Kernel | Linux 4.14, ARM64. In the source, the chip is called `exynos9610` everywhere: the 9610 and the 9611 share all of it |
| Tested with | LineageOS 23.2 (nightly of 26 December 2026), Magisk 31.1, bootloader P610XXS7FYD1 |
| Boot image | header version 2, page size 2048, device tree inside, 61,865,984 bytes, separate `dtbo` partition |

## Stock speeds and voltages

Read from the power firmware's table on **one** tablet. The voltages depend on how good the chip is (Samsung grades each one at the factory), so yours can differ. **Bold** steps are in the table but not offered by Samsung's kernel.

| Big cores, MHz | mV | Small cores, MHz | mV | GPU, MHz | mV | RAM, MHz | mV |
|---|---|---|---|---|---|---|---|
| **2704** | 1181.25 | **2054** | 1293.75 | 1053 | 950 | 2093 | 756.25 |
| **2600** | 1181.25 | **1950** | 1225 | 949 | 856.25 | 2002 | 737.5 |
| **2496** | 1181.25 | **1846** | 1118.75 | 839 | 781.25 | 1794 | 731.25 |
| 2314 | 1181.25 | 1742 | 1056.25 | 764 | 743.75 | 1539 | 693.75 |
| 2210 | 1137.5 | 1638 | 1000 | 683 | 700 | 1352 | 681.25 |
| 2184 | 1093.75 | 1534 | 943.75 | 572 | 656.25 | 1014 | 631.25 |
| 2080 | 1050 | 1456 | 906.25 | 546 | 650 | 845 | 606.25 |
| 1976 | 993.75 | 1326 | 850 | 455 | 612.5 | 676 | 587.5 |
| 1898 | 950 | 1222 | 818.75 | 385 | 587.5 | 546 | 587.5 |
| 1768 | 906.25 | 1118 | 781.25 | 338 | 581.25 | 419 | 581.25 |
| 1664 | 862.5 | 1053 | 762.5 | 260 | 581.25 | | |
| 1508 and slower | 800 | 910 and slower | 718.75 | | | | |

* "RAM voltage" is the supply of the memory **controller** and its PHY (`vdd_mif`). The RAM chips have supplies of their own (`vdd2_mem`, 1100 mV), which this project doesn't touch.
* The RAM bus is 32 bits wide in effect: 2093 MHz × 2 × 4 bytes = 16.7 GB/s at most. The best read test reached 14.7 GB/s at stock, 88 % of that.
* The CPU and the GPU reach the RAM on roads of their own, each 16 bytes wide and at 800 MHz in stock: 12.8 GB/s. [More](10-roads-to-the-ram.md)
* INT has 667, 533, 400, 200 and 100 MHz. It feeds the storage, the 2D engine, the scaler and the video codec, not the way from the CPU to the RAM.
