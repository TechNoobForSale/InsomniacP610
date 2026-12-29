# 09 Mistakes and open questions

Written down so that nobody has to make them again.

## Mistakes

| What was believed or done | What was true |
|---|---|
| "Read the ECT's address from the kernel's variable `ect_address`" | The variable only ever gets one value, so clang had shrunk it to a yes/no flag. The lab module read address 1, and the tablet crashed. The address must be calculated as in `ect_parser.c` |
| "For 2132 MHz, set everything to 2132, also the PHY's number" | That number must stay. Finding it took testing each part alone. [More](05-ram.md#the-one-register) |
| "The freeze means that 2132 MHz is too fast" | The clock was fine up to 2249. **After a failure, change one thing at a time before you call it a limit** |
| Calculating the PLL's clock in Hz with 32 bits | Overflows above 2147 MHz of RAM clock. Versions 0.2 and 0.2.1 had such bugs and were withdrawn |
| "The last GPU step brings less because the RAM is too slow" | Faster RAM didn't change the score. It is the GPU |
| "INT is the bus to the RAM. Forced to its maximum, nothing changed, so there is no limit on the way" | INT was the wrong clock. The CPU and the GPU have [roads of their own](10-roads-to-the-ram.md), and those did hold them back |
| Testing the RAM's speed only by reading | Reading shows the smallest gain (+3.4 %). Copying shows all of it (+7.5 %) |
| HeatGuard acting on the present temperature | The big cores rise too fast. 104 °C were reached. It has to look ahead |
| Test files pushed right before a crash | They were gone. Run `sync` first |
| "The GPU stops at 764 MHz, three steps below 1053, so the three added rows shifted a table" | The rows were fine, every step measured as real. hKtweaks had switched on another governor, and that one got stuck. [More](04-cpu-and-gpu.md#governors). **Read back which governor is active before looking for a bug in the table** |
| "It froze on restart, so a voltage is too low" | The log showed a clean shutdown and then an endless loop in the CPU driver. [More](04-cpu-and-gpu.md#restart-and-sleep-with-a-raised-minimum). **Read `last_kmsg` first** |
| Version 1.0.0 without a 3D test through hKtweaks | The governor bug was in it. Set everything in the app that people will use, then run a 3D test |
| Lab scripts with big cores at 1352 MHz | The heat was fine, but the numbers were too low. The final measurements hold them at 2080 |

## Not verified

* A long 3D load on the kernel's own rows 1105 to 1196. The Wild Life scores are from version 0.1.
* The other two hidden big steps (2600, 2704) and the three hidden small ones.
* HeatGuard's peak temperature since version 0.2.
* Whether the power chip follows each voltage table exactly (`voltcheck.sh` is there for it).
* 2249 MHz at 800 mV works in first use. Hours and days are open, and so is the lowest voltage that works.
* The RAM overclock over long deep sleep. The logic is tested on a PC only.
* The roads at 936 MHz: hours of 3D load, idle with the screen off, and many deep sleeps. The measurement and one run of 3DMark Wild Life passed, which are minutes, not hours.
* The roads above 936 MHz. The clock generator could give 1196.
* The SM-P615, and any other device or bootloader version.
* Battery life with any of this.

## Open questions

* **How fast can the RAM go?** The clock generator's *specified* range ends at 4500 MHz. The next steps would leave it.
* What does the PHY do with its MHz number? The read and write training of the saved blocks (`0x13c00`, `0x13e40`) could tell.
* Would tighter timings than Samsung's help the delay? The formulas make that easy to try.
* What limits the GPU's copy at 4.3 GB/s? The road doesn't explain it.
* INT reports 100 MHz as its clock no matter what it does. Its real clock isn't known.
