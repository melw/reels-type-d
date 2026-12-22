"""Structure-aware address mapping between two builds of the same firmware.

Exact byte runs (see `addr_map.py`) stop at the first changed address immediate.  The `.302` -> `.401`
code is the same program built from a slightly different tree, so *instruction shapes* (opcode and
register fields, with address/constant immediates masked) stay aligned.  This module aligns functions
by shape, which also exposes the new values of `lui`/`addiu` data references.

Typical use:

    d, _, g = addr_map.load_images()
    dm, gm = Image(d), Image(g)
    fn = locate_function(dm, gm, 0x2b7b7c)          # D function -> G function (or None)
    blocks = align_function(dm, gm, *fn)
    site = map_site(blocks, 0x2b7c90 - fn[0])       # offset inside D function -> offset inside G
    gsite = fn[1] + site
"""
import difflib
import struct

IMM_MASK = 0xFFFF0000


def shape(word):
    op = word >> 26
    if op == 0:                       # R-type: no address immediate
        return word
    if op in (2, 3):                  # j / jal: target changes, opcode does not
        return word & 0xFC000000
    return word & IMM_MASK            # I-type: drop imm; keeps opcode/rs/rt


def sign16(v):
    return v - 0x10000 if v & 0x8000 else v


class Image:
    def __init__(self, data, code_limit=0x340000):
        self.data = data
        self.code_limit = min(code_limit, len(data))
        n = len(data) // 4
        self.word_limit = n
        self.words = list(struct.unpack_from('<%dI' % n, data, 0))
        self.shapes = [shape(w) for w in self.words]

    def word(self, addr):
        return self.words[addr // 4]

    def shape_at(self, addr):
        return self.shapes[addr // 4]

    def u32(self, addr):
        return struct.unpack_from('<I', self.data, addr)[0]

    def sig(self, addr, n=12):
        i = addr // 4
        return tuple(self.shapes[i:i + n])


def func_start(img, site, back=0x1000):
    """Best-effort function start: nearest preceding `addiu sp,sp,-N`."""
    lo = max(0, site - back)
    cands = []
    for a in range(site, lo - 4, -4):
        w = img.word(a)
        if (w & 0xFFFF0000) == 0x27BD0000:       # addiu sp,sp,-imm
            cands.append(a)
    return cands


def find_signature(dst, sig, start=0, end=None):
    """All offsets in `dst` whose shape sequence equals `sig` (dst is an Image)."""
    if end is None:
        end = dst.word_limit * 4
    n = len(sig)
    out = []
    first = sig[0]
    words = dst.shapes
    lim = (end // 4) - n
    for i in range(start // 4, max(start // 4, lim)):
        if words[i] == first and tuple(words[i:i + n]) == sig:
            out.append(i * 4)
    return out


def align_score(d, g, d_start, g_start, span=0x200):
    """Fraction of instructions that line up over the first `span` bytes."""
    blocks = align_function(d, g, d_start, g_start, span)
    matched = sum(b.size for b in blocks if b.size)
    units = span // 4
    return matched / units if units else 0.0


def locate_function(d, g, d_start, n=12, span=0x400):
    """Locate the G equivalent of the D function starting at `d_start`.

    Returns (d_start, g_start) or None.  A unique shape-signature hit is used directly; when the
    signature is duplicated (the images contain many look-alike asset/table regions) the candidates
    are ranked by how well the following instructions align.
    """
    sig = d.sig(d_start, n)
    hits = find_signature(g, sig)
    if not hits:
        return None
    if len(hits) == 1:
        return d_start, hits[0]
    ranked = sorted(((align_score(d, g, d_start, h, span), h) for h in hits), reverse=True)
    score, h = ranked[0]
    if score >= 0.55:
        return d_start, h
    return None


def locate_window(d, g, site, n=16, span=0x400):
    """Locate a D instruction in G by matching the shape window that starts at the site."""
    sig = d.sig(site, n)
    if not sig:
        return None
    end = None if site >= d.code_limit else g.code_limit
    hits = find_signature(g, sig, end=end)
    if not hits:
        return None
    if len(hits) == 1:
        return hits[0]
    ranked = sorted(((align_score(d, g, site, h, span), h) for h in hits), reverse=True)
    return ranked[0][1] if ranked[0][0] >= 0.55 else None


def map_site(d, g, site):
    """Map one instruction site.  Returns (g_addr, d_func_start, g_func_start, method) or None."""
    hit = locate_window(d, g, site)
    if hit is not None:
        return hit, None, None, 'window'
    for fs in func_start(d, site):
        loc = locate_function(d, g, fs)
        if not loc:
            continue
        blocks = align_function(d, g, *loc)
        o = map_off(blocks, site - fs)
        if o is None:
            continue
        return loc[1] + o, fs, loc[1], 'align'
    return None


def locate_function_deep(d, g, d_start, probe=0x40, n=12):
    """Locate a function whose prologue changed by matching a deeper shape run."""
    for off in range(probe, 0x400, 4):
        sig = d.sig(d_start + off, n)
        hits = find_signature(g, sig)
        if len(hits) == 1:
            return d_start, hits[0] - off
    return None


def align_function(d, g, d_start, g_start, span=0x1000):
    """Align two functions by instruction shape.  Returns matching blocks in instruction units."""
    n = span // 4
    ds = d.shapes[d_start // 4:d_start // 4 + n]
    gs = g.shapes[g_start // 4:g_start // 4 + n]
    sm = difflib.SequenceMatcher(None, ds, gs, autojunk=False)
    return sm.get_matching_blocks()


def map_off(blocks, off):
    """Map an instruction offset (bytes) from D to G using alignment blocks.  None if not matched."""
    unit = off // 4
    for b in blocks:
        if b.a <= unit < b.a + b.size:
            return (b.b + (unit - b.a)) * 4
    return None


def find_refs(img, addr, radius=12):
    """Find `lui rt,hi` + use(rt,lo) pairs that form `addr`.

    MIPS splits a 32-bit address as hi = (addr + 0x8000) >> 16 and a sign-extended low halfword.
    """
    hi = ((addr + 0x8000) >> 16) & 0xFFFF
    lo = addr & 0xFFFF
    out = []
    for o in range(0, img.code_limit - 4, 4):
        w = img.word(o)
        if (w >> 26) != 0x0F or (w & 0xFFFF) != hi:
            continue
        rt = (w >> 16) & 31
        for k in range(1, radius):
            u = o + 4 * k
            w2 = img.word(u)
            op = w2 >> 26
            rs = (w2 >> 21) & 31
            if rs == rt and op in (0x09, 0x0D, 0x23, 0x2B, 0x25, 0x24) and (w2 & 0xFFFF) == lo:
                out.append((o, u, op))
                break
    return out


def decode_ref(img, lui_site, use_site):
    """Address built by a mapped lui/use pair."""
    hi = img.word(lui_site) & 0xFFFF
    return (hi << 16) + sign16(img.word(use_site) & 0xFFFF)


def map_data(dm, gm, addr, verbose=False):
    """Map a D data address to G by aligning every reference site.

    Returns (g_addr, votes, total, detail): the most common decoded G address and how many references agreed.
    """
    refs = find_refs(dm, addr)
    votes = {}
    total = 0
    detail = []
    for lui, use, op in refs:
        total += 1
        r1 = map_site(dm, gm, lui)
        r2 = map_site(dm, gm, use)
        if not r1 or not r2:
            detail.append((lui, use, None, 'nomap'))
            continue
        gl, gu = r1[0], r2[0]
        # the mapped pair must still be a lui / use pair in G
        if (gm.word(gl) >> 26) != 0x0F or (gm.word(gl) >> 16) & 31 != (gm.word(gu) >> 21) & 31:
            detail.append((lui, use, None, 'shape'))
            continue
        ga = decode_ref(gm, gl, gu)
        votes[ga] = votes.get(ga, 0) + 1
        detail.append((lui, use, ga, 'ok'))
    if not votes:
        return None, 0, total, detail
    best = max(votes.items(), key=lambda kv: kv[1])
    if verbose:
        for lui, use, ga, why in detail:
            print(f'    ref D {lui:#08x}/{use:#08x} -> {ga and hex(ga)} [{why}]')
    return best[0], best[1], total, detail
