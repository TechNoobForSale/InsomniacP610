# 06 Heat

## Samsung's limits

The device tree's temperatures aren't the real ones. The bootloader's table (ECT) overrides them:

| | Slows down from | Then |
|---|---|---|
| Big cores | 83 °C, control loop. 2080 MHz at most from 80 °C | cores switched off at 96 °C |
| Small cores | 76 °C, in fixed steps | |
| GPU | 80 °C, control loop aims at 88 °C | |
| All | 115 °C: hardware shutdown | |

The big cores make very fast peaks. Under full load they gain 20 °C in a fraction of a second. So the tablet reached Samsung's limits all the time, without being hot to the touch.

## HeatGuard

In `drivers/soc/samsung/insomniac.c`:

* **Limit 100 °C** for big cores, small cores and GPU, each on its own. Change it in `heat_limit` (60 to 103).
* It takes the clock down **by one step** (up to four if the temperature is far over), starting from the speed that made the heat. At 3 °C below the limit it goes up again, a step at a time.
* It **looks 150 ms ahead**: near the limit, the rise of the last checks is continued. Waiting for the 100 would be too late for the big cores.
* It checks every 20 ms from 80 °C, and once a second when cool. The sensors' interrupts wake it earlier.
* It never goes below 1456 MHz (big), 1118 MHz (small) and 455 MHz (GPU).

Samsung's limits stay as a second line behind it, moved to 104 to 111 °C. **The hardware shutdown at 115 °C isn't touched.**

Version 0.1 only looked at the present temperature. The tablet reached 104 °C with it. In a simulation with that behaviour, the new version peaks at 101.5 °C instead of 107. **This hasn't been measured on the tablet yet.** To see your own peaks:

```
adb shell "su -c 'cat /sys/kernel/insomniac/heat'"
```
