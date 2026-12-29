# 10 The roads from the CPU and the GPU to the RAM

A faster RAM only helps if the data can get to it. The CPU and the GPU each have a road to the RAM inside the chip, and both were left at **800 MHz**, no matter how fast the RAM ran. Since version 1.1.0 they run at **936 MHz** while the RAM is at its fastest speed.

| | Clock | Stock | 1.1.0 |
|---|---|---|---|
| **CPU's road**: CCI-550, the cache coherent interconnect. The older Exynos chips have their SCI here | `CORE_CCI` | 800 MHz | **936 MHz** |
| **GPU's road**: its port of the crossbar `TREX_D_CORE` | `CORE_G3D` | 800 MHz | **936 MHz** |
| Everything else: screen, camera, video codec | `CORE_BUS` | 666 MHz | 666 MHz, not touched |

## How it was found

* In Samsung's clock tables, three clocks lead into the block that sits in front of the RAM controllers: the three above.
* The kernel never sets them. **The power firmware does, in the row of the RAM speed.** With the RAM at 2093, 2002 or 1794 MHz, both roads get 800 MHz. At 1539 and 1352 MHz they get 667.
* So a RAM overclock doesn't move them, and neither does INT. INT feeds the storage, the 2D engine, the scaler and the video codec on this chip.

**The proof**, with the RAM fixed at 2249 MHz and only one road slowed down to 667 MHz (-16.7 %):

| | CPU's road at 667 | GPU's road at 667 |
|---|---|---|
| CPU write, 4 big cores | **-14.1 %** | 0 |
| CPU read, 4 big cores | **-10.6 %** | -0.2 % |
| GPU write | 0 | **-13.5 %** |
| GPU read | -0.1 % | **-7.3 %** |

Each road only holds back its own side. The numbers also give the width: 10.54 of 10.66 GB/s for the CPU's writes, if a road carries **16 bytes per clock**.

## What 936 MHz brings

RAM 2249 MHz at 800 mV, GPU 1053 MHz, big cores held at 2080 MHz. The two settings took turns for five rounds, and no wrong data was seen:

| | 800 MHz | 936 MHz | |
|---|---|---|---|
| **CPU write, 4 big cores** | 12.26 GB/s | **13.43 GB/s** | **+9.4 %** |
| **GPU write** | 11.98 | **12.70** | **+6.0 %** |
| CPU read, 4 big cores | 11.35 | 11.80 | +3.8 % |
| GPU read | 10.56 | 10.78 | +2.8 % |
| CPU write, 8 cores | 14.75 | 14.97 | +1.5 % |
| CPU copy, 4 big cores | | | +1.3 % |
| CPU copy, 8 cores | 7.32 | 7.42 | +1.1 % |
| GPU copy | 4.27 | 4.29 | +0.8 % |
| CPU read, 8 cores | 15.38 | 15.57 | +0.4 % |
| Delay of one access | 147.1 ns | 144.0 ns | -2.3 % |

(The percentages are medians of the rounds, so they can differ a little from the quotient of the two columns.)

* **Writes gain most**, because they filled the road: 96 % of it at 800 MHz, 90 % at 936.
* **All eight cores together hardly gain.** They already reach 82 to 87 % of the 17.99 GB/s that 2249 MHz can give. There the RAM is the limit again.
* **3DMark Wild Life doesn't notice**: 908 points with the RAM at 2249 and the roads at 936 MHz, 901 with everything at stock, both at GPU 1053 MHz. That is the margin of error. This GPU is limited by its three cores there. The run finished without a problem.
* The GPU's copy doesn't care about the road. What holds it back isn't known.

[`roadbw.sh`](../tools/roadbw.sh) repeats this measurement on your device.

## How it works

The two roads can choose between four sources. Three are fixed: 800, 667 and 533 MHz. The fourth is half of `PLL_MMC`, a clock generator for the SD card that always runs at 800 MHz. Samsung's limits allow it 600 to 1200 MHz.

The row of a RAM speed is ten bytes. For the fastest one it is at `0x12568`:

| Byte | | Stock | Now |
|---|---|---|---|
| 0 | setting of the RAM's PLL | 0 | 0 |
| **1** | **setting of `PLL_MMC`** | 0: 800 MHz | **8**: 936 MHz |
| 2 | source of the RAM's control bus | 0 | 0 |
| **3** | **source of the CPU's road** | 0: 800 MHz | **3**: `PLL_MMC` |
| **4** | **source of the GPU's road** | 0: 800 MHz | **3**: `PLL_MMC` |
| 5 | source of the rest | 0: 666 MHz | 0 |
| 6-9 | dividers minus one | 1, 0, 0, 0 | 1, 0, 0, 0 |

1. Setting 8 of `PLL_MMC` (`0x12560`) isn't used by any speed. It becomes `36 << 16 | 1 << 8`: 26 MHz × 36 = 936 MHz.
2. The divider that halves `PLL_MMC` (`0x121018a4`, bit 0) is switched off. The driver first checks that nobody else uses that output.
3. The firmware takes the SD card off this PLL by itself before it changes it.
4. The **voltage** is `VDD_INT`. While the RAM is at 1794 MHz or above, the firmware asks for the voltage of INT's 533 MHz row (`0x12670`). The driver raises that row by 6.25 mV for every 13.3 MHz, which is the slope of Samsung's own table: 718.75 → 787.5 mV on this tablet.

All of this is written while the RAM waits at 1539 MHz, where the row isn't in use. The firmware's own code went through 270 speed changes with the changed tables in an [emulator](../tests/road_switches.py): voltage first, PLL only while unused, stock clocks at all other speeds.

* **After the start:** 95 seconds, right after the RAM. Not after a crash, like the RAM.
* **Deep sleep** resets the clock controller. The roads go to stock before it and get their clock back afterwards.
* **Unknown tables or clocks:** `road` doesn't exist then, and the kernel log has a line with `unknown road table`.

## Your own setting

```
adb shell "su -c 'cat /sys/kernel/insomniac/road'"                 what is set, and what the clock registers say right now
adb shell "su -c 'echo 936 > /sys/kernel/insomniac/road'"          MHz, voltage by the formula above
adb shell "su -c 'echo 936 775 > /sys/kernel/insomniac/road'"      MHz and mV
adb shell "su -c 'echo stock > /sys/kernel/insomniac/road'"        back to 800 MHz
```

`road` also shows 800 or 667 MHz when the RAM happens to run slower at that moment. This is right: only its fastest speed has the faster roads.

832 to 1196 MHz in steps of 26 are accepted, up to 912.5 mV. **832 to 936 MHz were tested, about 75 GB per step. Nothing above 936 MHz has ever run on a device.** A road that is too fast can freeze it or corrupt data.
