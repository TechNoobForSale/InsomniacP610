# 07 Building

Linux on a normal PC. About 3.5 GB for the source and the build.

## Compiler

**LLVM 21.1.8**, from the [LLVM releases](https://github.com/llvm/llvm-project/releases/tag/llvmorg-21.1.8) (`LLVM-21.1.8-Linux-X64.tar.xz`). Other versions haven't been tried. No GCC is needed for the kernel, but the usual tools are: `make`, `flex`, `bison`, `bc`, `libssl-dev`, `python3`.

## Kernel

```
git clone --depth 1 https://github.com/TechNoobForSale/InsomniacP610
cd InsomniacP610
export PATH=/path/to/LLVM-21.1.8-Linux-X64/bin:$PATH

mkdir ../out
cp insomniac/config/p610.config ../out/.config

make O=../out ARCH=arm64 CC=clang LD=ld.lld AR=llvm-ar NM=llvm-nm \
     OBJCOPY=llvm-objcopy OBJDUMP=llvm-objdump STRIP=llvm-strip \
     CLANG_TRIPLE=aarch64-linux-gnu- CROSS_COMPILE=aarch64-linux-gnu- \
     -j$(nproc) Image
```

This was checked with a fresh clone: it takes about 5 minutes on 4 cores, and gives the release's kernel. Only the build date and the names of the folders in it differ.

The kernel is `../out/arch/arm64/boot/Image`. The config is that of the LineageOS kernel (`exynos9611-gta4xlwifi_defconfig`) with one difference: `CONFIG_LOCALVERSION="-Insomniac"`.

## Boot image

Take a boot image that works on your tablet, unchanged or patched by Magisk, and swap only the kernel:

```
python3 -I insomniac/tools/pack.py boot.img ../out/arch/arm64/boot/Image new/boot.img
cd new && tar --format ustar --owner 0 --group 0 -cf Insomniac.tar boot.img
```

Ramdisk, device tree, kernel command line and size stay as they are. Flash the `.tar` as in [02](02-install-and-use.md#flash).

## Test programs

For the device, static, they run on any ARM64 Linux or Android:

```
make -C insomniac/tools                 needs aarch64-linux-gnu-gcc
```

| | |
|---|---|
| `rambw.sh` | read, write and copy speed, stock against overclocked |
| `ramclimb.sh` | climbs from 2132 to 2249 MHz and checks the memory at each step |
| `ramboot.sh` | what the RAM does after every start |
| `voltcheck.sh` | does the power chip follow the voltage tables? |
| `cpuclock` | real CPU clock of each cluster |

Push the scripts and the programs to `/data/local/tmp/` and run them there as root.

## Lab modules

```
make -C insomniac/tools/lab KSRC=$PWD KOUT=$PWD/../out
```

A module fits only the kernel it was built with.

## Tests

```
pip install unicorn capstone
insomniac/tests/run.sh acpm.bin
```

They take the table code out of the kernel source, build it for the PC, and let it work on a copy of your device's firmware SRAM. For the GPU, every possible switch from one speed to another then runs through **the firmware's own code** in an emulator, and the register writes are compared with those of the untouched table. `acpm.bin` is your own dump, see [porting](08-porting.md#1-dump).
