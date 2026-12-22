"""Map addresses between two near-identical firmware images.

The Type D mod is written against the `.302` image.  Type E uses the G3026 `.401` image, which is built
from the same application but with different resource blocks, so code shifts by small, piecewise-constant
amounts.  `git diff` cannot be used on the raw images, so this module builds exact matching runs:

  * index every `BLOCK`-byte window of the destination on a `STRIDE` grid, keeping only unique windows
  * walk the source on the same grid and, on a unique hit, extend the match byte-for-byte
  * at query time the run containing the address gives the shift; a nearby run can be used as a fallback
    (the caller must verify the expected instruction before trusting a fallback)

`Mapping.map()` returns `(address, quality)` where quality is one of:
  ``inside``   -- address lies inside an exact matching run
  ``near``     -- address is in a hole between runs, but within `max_gap` of one
  ``far``      -- only a distant run was found (do not trust without verification)
  ``none``     -- nothing found
"""
import bisect
import struct

BLOCK = 32
STRIDE = 4


def u32(img, off):
    return struct.unpack_from('<I', img, off)[0]


def _index(dst, lo, hi):
    idx = {}
    end = min(hi, len(dst)) - BLOCK + 1
    for o in range(lo, end, STRIDE):
        key = dst[o:o + BLOCK]
        prev = idx.get(key)
        if prev is None:
            idx[key] = o
        elif prev >= 0:
            idx[key] = -1
    return idx


def build_runs(src, dst, lo=0, hi=None, block=BLOCK, stride=STRIDE):
    """Return a list of (src_start, dst_start, length) exact matching runs."""
    if hi is None:
        hi = min(len(src), len(dst))
    idx = _index(dst, lo, hi)
    runs = []
    i = lo
    end = min(hi, len(src)) - block + 1
    while i < end:
        d = idx.get(src[i:i + block])
        if d is not None and d >= 0:
            # extend backwards a little; the hit need not be at the true start of the run
            b = 0
            while b < 64 and i - b - 1 >= 0 and d - b - 1 >= 0 and src[i - b - 1] == dst[d - b - 1]:
                b += 1
            s, t = i - b, d - b
            n = min(len(src) - s, len(dst) - t)
            L = 0
            while L < n and src[s + L] == dst[t + L]:
                L += 1
            if L >= block:
                runs.append((s, t, L))
                i = s + L
                continue
        i += stride
    runs.sort()
    return runs


class Mapping:
    def __init__(self, runs, src_len, dst_len):
        self.runs = runs
        self.starts = [r[0] for r in runs]
        self.src_len = src_len
        self.dst_len = dst_len

    def map(self, q, max_gap=0x400):
        if q < 0 or q >= self.src_len:
            return None, 'none'
        i = bisect.bisect_right(self.starts, q) - 1
        for j in (i, i + 1):
            if 0 <= j < len(self.runs):
                s, t, L = self.runs[j]
                if s <= q < s + L:
                    return t + (q - s), 'inside'
        best = None
        for j in (i, i + 1):
            if not (0 <= j < len(self.runs)):
                continue
            s, t, L = self.runs[j]
            gap = s - q if q < s else q - (s + L - 1)
            if best is None or gap < best[0]:
                best = (gap, j)
        if best is None:
            return None, 'none'
        gap, j = best
        s, t, L = self.runs[j]
        qc = min(max(q, s), s + L - 1)
        a = t + (qc - s) + (q - qc)
        if gap <= max_gap:
            return a, 'near'
        return a, 'far'

    @property
    def coverage(self):
        return sum(L for _, _, L in self.runs)


def make_map(src, dst, lo=0, hi=None, **kw):
    runs = build_runs(src, dst, lo, hi, **kw)
    return Mapping(runs, len(src), len(dst))


def chain(first, second):
    """Compose two mappings (src -> middle -> dst)."""
    class Chained(Mapping):
        def map(self, q, max_gap=0x400):
            mid, q1 = first.map(q, max_gap)
            if mid is None:
                return None, 'none'
            out, q2 = second.map(mid, max_gap)
            if out is None:
                return None, 'none'
            # report the worse of the two qualities
            order = {'inside': 0, 'near': 1, 'far': 2, 'none': 3}
            qual = q1 if order[q1] >= order[q2] else q2
            return out, qual
    return Chained([], len(src) if False else first.src_len, second.dst_len)


def load_images():
    """Load the D `.302`, D `.304` and G3026 `.401` unpacked images from their standard locations."""
    import os
    import ntk
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    d = open(os.path.join(root, 'base/vd-FWDV280-D.rbn'), 'rb').read()
    g = open(os.path.join(root, 'targets/type_e/base/stock-401.rbn'), 'rb').read()
    raw304 = open(os.path.join(root, '../dumps/DUMP_304.BIN'), 'rb').read()
    try:
        d304 = ntk.unpack(raw304[0x4000:])
    except Exception:
        d304 = ntk.unpack(raw304)
    return d, d304, g


if __name__ == '__main__':
    import sys
    d, d304, g = load_images()
    print(f'D {len(d):#x}  D304 {len(d304):#x}  G401 {len(g):#x}')
    dd = make_map(d, d304, 0, 0x340000)
    dg = make_map(d304, g, 0, 0x340000)
    print(f'D->D304  runs {len(dd.runs):5d}  coverage {dd.coverage:#x}')
    print(f'D304->G  runs {len(dg.runs):5d}  coverage {dg.coverage:#x}')
    d2g = chain(dd, dg)
    sites = {
        'rtc':       (0x06A2C4, 0x000FA021),
        'bitrate':   (0x240588, 0x000318C0),
        'qpA':       (0x241074, 0x2A85000A),
        'qpB':       (0x241078, 0x2403000A),
        'film':      (0x2F1C60, 0x8C840000),
        '3dnr':      (0x2B9D0C, 0x1202001B),
        'wb_call':   (0x2B7C90, 0x0C0ADEDF),
        'fpsA':      (0x1F20C8, 0x3407D2F0),
        'fpsB':      (0x1F20CC, 0xACA70000),
        'ontimerA':  (0x11E344, 0x27BDFF10),
        'ontimerB':  (0x11E348, 0xAFBE00E8),
        'compose':   (0x10BC70, 0x0C043059),
        'ae_exp0':   (0x2B6950, 0x0C077E67),
        'ae_gain0':  (0x2B697C, 0x0C077E23),
        'ae_calc':   (0x2B6BDC, 0x0C079215),
        'zoom':      (0x114DDC, 0x0C047AA8),
        'setdate':   (0x069EA0, 0x27BDFFD0),
        'geometry':  (0x2BFEB0, 0x0C0CEBB1),
        'width':     (0xDDC718, 0x00000640),
        'height':    (0xDDC71C, 0x000004B0),
    }
    for name, (a, exp) in sites.items():
        ga, q = d2g.map(a)
        if ga is None:
            print(f'{name:10} {a:#08x}: none')
            continue
        got = u32(g, ga) if 0 <= ga < len(g) - 4 else None
        ok = 'OK' if got == exp else 'diff'
        print(f'{name:10} D {a:#08x} -> G {ga:#08x} [{q:6}] got {got:#010x} exp {exp:#010x} {ok}')
