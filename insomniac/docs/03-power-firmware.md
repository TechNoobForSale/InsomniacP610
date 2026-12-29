# 03 The power firmware

This is the part to understand first. Everything else follows from it.

## Who sets the clocks

Not Linux. The kernel sends a request ("RAM, 2093000 kHz") to a small ARM processor that runs its own firmware, called **ACPM** in Samsung's source. The firmware looks the speed up in a table, sets the voltage at the power chip, switches the clock and, for the RAM, loads the timings.

The bootloader fills that table at every start from a parameter block (**ECT**) and from the chip's factory grading (ASV). The table sits in the firmware's SRAM. Linux maps that SRAM anyway, and **it can write to it**. The firmware reads the table anew on every speed change, so a changed row counts from the next switch on.

Consequences:

* No signed code has to be changed. Bootloader and firmware stay as they are.
* A restart undoes everything, because the bootloader writes the table again.
* Fake overclocks happen when only the kernel's own copy of the table is changed: Linux then *believes* in a speed that the firmware never sets.

## Memory map

Physical address `0x2039000`, 0x15000 bytes. The firmware's code is linked to run at 0, so the offsets below are also the addresses you see in a disassembly. **They belong to the firmware of bootloader P610XXS7FYD1.** Other devices and versions can differ, see [porting](08-porting.md).

| Offset | |
|---|---|
| `0x0dc98` | switch routine for clocks that are made by a PLL alone (GPU) |
| `0x0e49c` | switch routine for the RAM: `(domain, from kHz, to kHz)`, domain at `0x11d9c` |
| `0x0c894`, `0x0ee6c` | start of the RAM after power-on and after deep sleep |
| `0x123c8` | pointer to the speed table, read at every use |
| `0x12400` | **speed table** (`fvmap` in Samsung's source) |
| `0x13000`, `0x130f0` | **RAM timing tables** and their directory |
| `0x139c0` to `0x13bff` | zeros, unused |
| `0x13c00`, `0x13e40` | saved results of the RAM training, one block per channel |

## Speed table

Starts with 24 bytes per clock, in the order MIF (RAM), INT, CPUCL0 (small cores), CPUCL1 (big cores), G3D (GPU), INTCAM, CAM, DISP, AUD, CP:

```
u8  type, levels, members, plls, muxes, dividers
u16 gear ratio
u8  initial level, gates, reserved[2]
u16 block address[3]
u16 offset of the member list
u16 offset of the rates and voltages    { u32 kHz, u32 uV } per level, fastest first
u16 offset of the level table           one byte per member and level: which PLL row, mux input, divider
```

All offsets count from the start of the speed table. The first entries of the member list point to PLL descriptions: `u32 address, u16 lock time, u16 rows`, followed by one PLL word per row.

* **A PLL word** is `M << 16 | P << 8 | S`. Clock = 26 MHz × M / P / 2^S.
* The firmware looks for the first row whose rate is not higher than the request. So rows can be replaced or added freely, as long as they stay sorted.
* **RAM:** PLL word of the fastest speed at `0x1250c` (stock `0x01e30300`: M 483, P 3, S 0), rate at `0x125cc`, voltage at `0x125d0`. The RAM runs at **half** the PLL's clock: 26 × 483 / 3 / 2 = 2093 MHz. The level table (`0x12568`, ten bytes per speed) also has the clocks of the CPU's and the GPU's [roads to the RAM](10-roads-to-the-ram.md#how-it-works).
* **GPU:** 11 rows, header at `0x12460`. The next clock's data follows directly, so there is no room to add rows in place.

## RAM timing tables

The directory at `0x130f0` has entries of four words: key, offset from `0x13000`, words per level, levels.

| | Offset | Per level | |
|---|---|---|---|
| controller timings | `0x131a0` | 18 words (`0x48` bytes) | row access, refresh, latencies |
| PHY | `0x13548` | 8 words (`0x20` bytes) | the first word has the RAM speed in MHz in its top 12 bits. **[Don't change it](05-ram.md#the-one-register)** |

There are 11 levels: the ten speeds and the 800 MHz that is used on the way from one speed to another.

## How the RAM changes its speed

Seen by running the firmware's own routine in an emulator ([`emu_ram.py`](../analysis/emu_ram.py)):

1. raise the voltage, if the new speed needs more
2. switch the RAM to 800 MHz from another PLL
3. set the RAM's PLL to the new word and wait until it has locked
4. load the timings of the new level, by its number
5. switch back to the RAM's PLL
6. lower the voltage, if the new speed needs less

## Looking at it yourself

| | |
|---|---|
| [`tools/lab/`](../tools/lab/) | kernel module and script that copy the SRAM and the ECT to files, read-only |
| [`fvmap.py`](../analysis/fvmap.py) | prints the speed table |
| [`tim.py`](../analysis/tim.py) | RAM parameters in the ECT, and where they ended up in the SRAM |
| [`ect.py`](../analysis/ect.py) | blocks of the ECT |
| [`thumbdis.py`](../analysis/thumbdis.py) | disassembles the firmware |
| [`emu_ram.py`](../analysis/emu_ram.py), [`emu_gpu.py`](../analysis/emu_gpu.py) | run the firmware's switch routines on a PC and list every register they write |

**Take the dump before you install this kernel**, or with the RAM at stock. The three added GPU rows are in the SRAM as soon as this kernel runs, and the [offline tests](../tests/) need an untouched table.
