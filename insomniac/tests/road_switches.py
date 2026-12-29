# Sends the RAM's speed changes through the device's own firmware code
# (emulated) with the tables that insomniac_road.c writes, and checks the order
# in which it sets voltage, PLL, sources and dividers of the two roads.
import glob, os, struct, sys
from multiprocessing import Pool
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'analysis'))
import emu_ram as emu

LEVELS = [2093000, 2002000, 1794000, 1539000, 1352000, 1014000, 845000, 676000, 546000, 419000]
STOCK = sys.argv[1]
CMU = 0xa2100000                    # CMU_TOP as the firmware sees it
NAMES = {CMU + 0x1020: 'MUX_G3D', CMU + 0x1018: 'MUX_BUS', CMU + 0x1828: 'DIV_G3D', CMU + 0x1820: 'DIV_BUS',
         CMU + 0x1878: 'DIV_BUSP', CMU + 0x100: 'PLL_MMC', CMU + 0x10c: 'MMC_K', CMU + 0x1040: 'MUX_SDCARD',
         0xa0400120: 'PLL_MIF', CMU + 0x18a4: 'DIV_MMC'}
QUEUED = {0x101c: 'MUX_CCI', 0x1824: 'DIV_CCI', 0x1074: 'MUX_MIF'}   # carried out by a sequencer in the CMU

def steps(log):
    out, queue = [], {}
    for a, v in log:
        if isinstance(a, str): out.append((a, v))
        elif 0xa2103c10 <= a <= 0xa2103c28: queue[a] = v
        elif a == 0xa2103c00 and v == 0x261:
            for q in sorted(queue):
                w = queue[q]
                if w >> 31: continue
                if w & 0xffff in QUEUED: out.append((QUEUED[w & 0xffff], w >> 16 & 15))
            queue = {}
        elif a in NAMES: out.append((NAMES[a], v))
    return out

def job(a):
    name, frm, to = a
    r = emu.go(name, (0x11d9c, frm, to)); s = steps(r['log']); s0 = steps(emu.go(STOCK, (0x11d9c, frm, to))['log'])
    mhz, uV = (int(x) for x in os.path.basename(name)[5:-4].split('_'))
    word = mhz // 26 << 16 | 0x100; wrong = set()
    if r['err'] or r['ret'] or r['pc'] != '0x1f000': wrong.add('did not finish')
    src = dict.fromkeys(('MUX_CCI', 'MUX_G3D'), 3 if frm == LEVELS[0] else 0)
    volt, pll = None, word if frm == LEVELS[0] else 0
    for k, v in s:
        if k == 'V3':
            volt = v
            if 3 in src.values() and v < uV: wrong.add('voltage too low')
        if k == 'PLL_MMC':
            if 3 in src.values(): wrong.add('PLL changed while in use')
            if v >> 31: pll = v & 0x3ff3f07
        if k in src:
            src[k] = v
            if v == 3 and (volt is None or volt < uV): wrong.add('voltage late')
            if v == 3 and pll != word: wrong.add('wrong clock')
    last = dict(s)
    if to == LEVELS[0]:
        if any(last['MUX_' + k] != 3 or last['DIV_' + k] for k in ('CCI', 'G3D')) or last['MUX_BUS'] or last['DIV_BUS'] or last['V3'] != uV:
            wrong.add('wrong at the end')
    else:
        same = lambda q: [x for x in q if x[0] not in ('V3', 'PLL_MMC', 'MMC_K', 'MUX_SDCARD')]
        mmc = lambda q: [x for x in q if x[0] == 'PLL_MMC'][-1:]
        if same(s) != same(s0): wrong.add('differs from stock')
        if mmc(s) and mmc(s) != mmc(s0): wrong.add('PLL_MMC not back at 800')
    return os.path.basename(name), frm, to, sorted(wrong)

if __name__ == '__main__':
    top = LEVELS[0]
    jobs = [(n, f, t) for n in sorted(glob.glob(sys.argv[2] + '/road_*.bin')) for f in LEVELS for t in LEVELS if f != t and top in (f, t)]
    with Pool() as p: res = p.map(job, jobs, 4)
    bad = [r for r in res if r[3]]
    for r in bad: print('  WRONG', *r)
    print('  %d switches to and from the fastest speed, wrong: %d' % (len(res), len(bad)))
    sys.exit(bool(bad) or not res)
