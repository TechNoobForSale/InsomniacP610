# 02 Install and use

## Before you start

* SM-P610, bootloader unlocked, LineageOS 23.2 running.
* Keep a boot image that works: the `boot.img` of your LineageOS build, or your Magisk-patched one. That is the way back.
* The kernel is flashed as part of a boot image. **Every LineageOS update replaces the boot image**, so the kernel has to be flashed again after an update.

## Flash

With Odin (tested with 3.14.4):

1. `adb reboot download`
2. Put the `.tar` with the `boot.img` in the **AP** slot, leave Auto Reboot on, press Start.

The release image without root contains LineageOS's own ramdisk. For root, patch the `boot.img` inside with the Magisk app before flashing, pack it into a `.tar` again (`tar --format ustar -cf boot.tar boot.img`), and flash that.

### Way back

If it doesn't boot: hold **Volume Down + Power** until the screen goes black, then hold **both volume buttons** with the USB cable connected to reach download mode. Flash your old boot image. Nothing but the boot partition is changed.

## What happens by itself

| | |
|---|---|
| CPU | starts at 2314 / 1742 MHz, Samsung's limits |
| GPU | starts at 1053 MHz, Samsung's limit |
| RAM | starts at 2093 MHz. 90 seconds after the kernel's start it goes to **2249 MHz at 831.25 mV** |
| Roads to the RAM | 800 MHz, and 95 seconds after the start 936 MHz, also not after a crash. [More](10-roads-to-the-ram.md) |
| After a crash | the RAM stays at stock until the next ordinary restart |
| Deep sleep | the RAM goes to stock before, and back to its fast speed after |
| HeatGuard | on, 100 °C |

## CPU and GPU: hKtweaks

* Raise the maximum clocks in the CPU and GPU sections. The GPU steps above 1053 are 1105, 1150 and 1196 MHz.
* GPU governor: **Booster** and **Interactive** follow the load. **Static** ignores it and walks up and down through the steps, so it is only good for tests. In version 1.0.0, hKtweaks' Booster switched on Static, and the GPU could stay at 764 MHz. Fixed since 1.0.1.
* **Minimum CPU clock locked to the maximum, or the performance governor:** before version 1.0.2, the tablet froze for about 20 seconds at every restart with these settings, and sleep has the same code. Lower the minimum before you restart to flash 1.0.2.
* 764 MHz in light use is normal: LineageOS asks for at least that during expensive screen effects. Look at the clock while a 3D test runs.
* Voltages: every speed can be changed on its own, in steps of 6.25 mV, down to 200 mV below stock.
* **Leave "apply on boot" off until your settings have proven themselves.** Without it, a restart undoes everything.

## RAM

**hKtweaks can't set the RAM speed.** Use a root shell. The commands work as they are on a PC with adb:

```
adb shell "su -c 'cat /sys/kernel/insomniac/ram_top'"                    what is set, and the real clock right now
adb shell "su -c 'echo 2249 800 > /sys/kernel/insomniac/ram_top'"        2249 MHz at 800 mV, until the next restart
adb shell "su -c 'echo stock > /sys/kernel/insomniac/ram_top'"           back to 2093 MHz
```

MHz from 2093 to 2249 (it takes the nearest speed the clock generator can make, 4.33 MHz apart), mV from 700 to 850.

To change what happens after every start, use [`ramboot.sh`](../tools/ramboot.sh):

```
adb push ramboot.sh /data/local/tmp/
adb shell "su -c 'sh /data/local/tmp/ramboot.sh 2249 800'"               your own speed and voltage
adb shell "su -c 'sh /data/local/tmp/ramboot.sh stock'"                  no RAM overclock after a start
adb shell "su -c 'sh /data/local/tmp/ramboot.sh default'"                back to the kernel's own 2249 at 831.25 mV
```

It installs a small Magisk start script. The "custom controls" of hKtweaks should be able to write to `ram_top` as well, but nobody has tried that yet.

### hKtweaks says 2093 MHz

**That is a name, not a measurement.** The fastest RAM step keeps its old name, because Samsung's code and the power firmware look steps up by it. What the step *does* has changed.

* The voltage in the **2093** row of "Memory Bus Voltage Control" is the voltage of the 2249 MHz step, and changing it there works.
* It can be overwritten once per boot: 90 seconds after the start, the kernel sets 2249 MHz with its own voltage. If hKtweaks applies yours earlier, it is lost. Use `ramboot.sh` for a permanent value.

See the real clock for yourself. This asks for the fastest step for a second (`1fefc8` is 2093000 in hex, the name again) and reads the clock generator's register:

```
adb shell "su -c 'exec 5>/dev/bus_throughput; echo 1fefc8 >&5; sleep 1; cat /sys/kernel/insomniac/ram_top'"
top 2249000 kHz 800000 uV +0, running at 2249000 kHz now (stock 2093000 kHz 756250 uV)
```

[`rambw.sh`](../tools/rambw.sh) goes further and measures how much faster the RAM really is.

## Roads to the RAM

The kernel sets them to 936 MHz by itself, 95 seconds after the start. hKtweaks doesn't show them. To look at them or switch them off, use a root shell, see [10](10-roads-to-the-ram.md#your-own-setting).

## All control files

| File | |
|---|---|
| `/sys/kernel/insomniac/version` | |
| `/sys/kernel/insomniac/ram_top` | the RAM's fastest speed now: `<MHz> <mV> [extra read latency 0-4]` or `stock` |
| `/sys/kernel/insomniac/ram_boot` | what the kernel sets 90 s after the start, same words. Shows if it was applied, or skipped after a crash |
| `/sys/kernel/insomniac/road` | clock of the CPU's and the GPU's [road to the RAM](10-roads-to-the-ram.md): `<MHz> [mV]` or `stock` |
| `/sys/kernel/insomniac/road_boot` | what the kernel sets 95 s after the start, same words |
| `/sys/kernel/insomniac/clocks` | real clocks of both CPU clusters, GPU and RAM, measured when you read it |
| `/sys/kernel/insomniac/heat` | temperatures, highest values, HeatGuard's present limits. Write anything to start over |
| `/sys/kernel/insomniac/heat_limit` | HeatGuard's limit, 60 to 103 °C |
| `/sys/kernel/insomniac/margin` | shifts all voltages of one part, by a request to the power firmware: `cpu_big -25000` (µV). Parts: `cpu_little`, `cpu_big`, `gpu`, `mif` |
| `/sys/kernel/insomniac/gpu_top` | replaces the GPU's fastest step until the next restart: `<kHz> <µV>`. For experiments |
| `/sys/kernel/insomniac/fvmap` | raw copy of the speed and voltage table |
| `/sys/devices/system/cpu/cpufreq/mp-cpufreq/cluster0_volt_table`, `cluster1_volt_table` | CPU voltages, `<kHz> <µV>` or `stock` |
| `/sys/devices/platform/11500000.mali/volt_table` | GPU voltages |
| `/sys/class/devfreq/17000010.devfreq_mif/volt_table` | RAM controller voltages |
