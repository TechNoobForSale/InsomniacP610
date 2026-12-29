# Test programs

Build the programs with `make` (needs `aarch64-linux-gnu-gcc`), push them with the scripts to `/data/local/tmp/`, and run the scripts as root:

```
adb push rambw ramcheck cpuclock roadbw rambw.sh roadbw.sh ramclimb.sh ramboot.sh voltcheck.sh /data/local/tmp/
adb shell "chmod 755 /data/local/tmp/rambw /data/local/tmp/ramcheck /data/local/tmp/cpuclock"
```

| Command (`adb shell "su -c '...'"`) | |
|---|---|
| `sh /data/local/tmp/rambw.sh` | speed of the RAM: stock against 2249 MHz. `rambw.sh 2184 800` for your own values |
| `sh /data/local/tmp/roadbw.sh` | the [roads to the RAM](../docs/10-roads-to-the-ram.md): 800 against 936 MHz, for the CPU and the GPU. Needs 1.1.0 |
| `sh /data/local/tmp/ramclimb.sh` | 2132 to 2249 MHz step by step, checks the memory at each one. **Can freeze the device.** `ramclimb.sh -25` tries it with 25 mV less |
| `sh /data/local/tmp/ramboot.sh` | shows what the kernel sets after a start. `ramboot.sh 2249 800`, `stock` or `default` changes it |
| `sh /data/local/tmp/voltcheck.sh` | does the power chip follow the voltage tables? |
| `/data/local/tmp/cpuclock` | real clock of each CPU cluster |

`roadbw` draws with the GPU, so it needs Android's libraries: `make roadbw NDK=<folder of the Android NDK>`. `ramcheck` is used by `ramclimb.sh`. The scripts need Insomniac 0.2.2 or newer. [`pack.py`](pack.py) runs on the PC and puts a kernel into a boot image. [`lab/`](lab/) is for [porting](../docs/08-porting.md).
