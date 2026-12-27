# Sends every speed change of the GPU through the device's own firmware code
# (emulated) with the stock table and with the extended one.
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'analysis'))
from emu_gpu import go

def image(name): return open(name, 'rb').read()
def table(d):       # {kHz: (uV, PLL word)}
    base = 0x12400; h = struct.unpack_from('<6B', d, base + 96); mem, rv, tab = struct.unpack_from('<3H', d, base + 96 + 18)
    pll = struct.unpack_from('<H', d, base + mem)[0]; t = {}
    for i in range(h[1]):
        khz, uV = struct.unpack_from('<2I', d, base + rv + 8 * i)
        t[khz] = (uV, struct.unpack_from('<I', d, base + pll + 8 + 4 * d[base + tab + i])[0])
    return t
def fine(r): return r['err'] is None and r['pc'] == '0x1f000' and r['ret'] == 0

stock, new = image(sys.argv[1]), image(sys.argv[2] + '/extended.bin')
a, b = table(stock), table(new); PLL = '0xa1430120'; bad = 0
for f in a:
    for t in a:
        x, y = go(stock, f, t), go(new, f, t)
        bad += not (fine(x) and fine(y) and x['log'] == y['log'] and x['w'] == y['w'])
print('  %d switches between stock speeds, different from stock: %d' % (len(a) ** 2, bad)); total = bad
bad = n = 0
for f in b:
    for t in b:
        if f == t or (f in a and t in a): continue
        r = go(new, f, t); n += 1
        plls = [i for i, e in enumerate(r['log']) if e[0] == PLL]; volts = [(i, e[1]) for i, e in enumerate(r['log']) if e[0].startswith('VOLT')]
        good = fine(r) and len(volts) == 1 and volts[0][1] == b[t][0] and r['regs'][int(PLL, 16)] & 0x3ff3f07 == b[t][1] & 0x3ff3f07
        # voltage up before the clock, down after it
        good = good and (volts[0][0] < plls[0] if t > f else volts[0][0] > plls[-1])
        if not good: bad += 1; print('  WRONG', f, t, volts, hex(r['regs'][int(PLL, 16)]), hex(b[t][1]))
print('  %d switches with the new speeds, wrong: %d' % (n, bad)); total += bad
bad = 0
for i in range(1, 5):
    half = image(sys.argv[2] + '/mid%d.bin' % i)
    for f in a:
        for t in a:
            if f != t: bad += go(stock, f, t)['log'] != go(half, f, t)['log']
print('  stock switches while the header is half written, different: %d' % bad); total += bad
sys.exit(total != 0)
