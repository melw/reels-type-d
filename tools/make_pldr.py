"""make_pldr.py - build the patch-loader FW96658T.BIN for one or more target builds.

Single-target card form (Type D example):

  python tools/make_pldr.py \
      --target-rbn build/vd-osd.rbn --target-bin build/vd-osd.bcl \
      --out out/build-<N>/FW96658T.BIN --build <N> [--dump <flash_dump.bin>]

For the universal card loader, build.py builds all four firmware-line groups with the same build
number and passes them with repeated --target-rbn / --target-bin / --target-name / --target-mod
options (the Type E group carries the runtime mod blob; the other groups use `-`):

  python tools/make_pldr.py \
      --target-rbn build/vd-osd.rbn --target-bin build/vd-osd.bcl --target-name D --target-mod - \
      --target-rbn build/type-d-303/vd-osd.rbn --target-bin build/type-d-303/vd-osd.bcl \
      --target-name D303 --target-mod - \
      --target-rbn build/type-d-304/vd-osd.rbn --target-bin build/type-d-304/vd-osd.bcl \
      --target-name D304 --target-mod - \
      --target-rbn build/type-e/vd-osd.rbn --target-bin build/type-e/vd-osd.bcl \
      --target-name E --target-mod build/type-e/mod.bin@0x80336f20:0x80345000:0x800 \
      --out out/universal/build-<N>/FW96658T.BIN --build <N> [--dump <flash_dump.bin>]

Each base in pldr/bases.txt with use = patch is matched to the target with the same unpacked size,
diffed against that target, and emitted into the shared base_* / run_* / pool[] tables. The loader
reads the unit's installed firmware from flash, recognises it by size + 32-bit word sum, patches it
into its matching target in RAM, applies the per-base runtime mod blob when one is selected
(base_mod[hit]), and boots it. Anything else boots unpatched with "Unknown firmware" and its code,
without touching the runtime-mod destinations. The file contains only our code and the target words
at the patched places, no complete Kodak firmware.

Steps: bases (pldr_common) -> per-target-base runs of differing words + one shared pool of target
words -> the unknown screen -> build/pldr/bases.h + mod.h + splashgen.h -> compile pldr/ with -DPATCH
-> raw image -> optional emulator test against a flash dump (tools/emu_pldr.py, needs `pip install
unicorn`).
"""
import argparse, bisect, os, struct, sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pldr_common as C   # noqa: E402

BLD = os.path.join(C.ROOT, 'build', 'pldr')
PAUSE_S = 15
OWN_TESTS = ('stockD', 'vdD', 'fw292', 'stock303', 'stock304', 'stockE')     # also tested through the own flash path (as if another bootloader)


def patch_tables(groups):
    """Diff each target's bases against its own target; merge runs and pool across all groups."""
    all_bases = [b for g in groups for b in g['bases']]
    fps = [C.fingerprint(b['img']) for b in all_bases]
    tfps = [C.fingerprint(g['tgt']) for g in groups]
    if len(set(fps)) != len(fps):
        C.die('two bases share a fingerprint')
    if len(set(tfps)) != len(tfps):
        C.die('two targets share a fingerprint')
    for g, tf in zip(groups, tfps):
        if tf in fps:
            C.die('target %s has the fingerprint of a base (target == an installed release?)' % g['name'])

    tab = {'size': [], 'sum': [], 'first': [], 'nrun': [], 'mod': [], 'off': [], 'len': [], 'pool_i': []}
    pool = []
    for g in groups:
        tgt = g['tgt']
        if len(tgt) % 4:
            C.die('target %s unpacked size %d is not a multiple of 4' % (g['name'], len(tgt)))
        n = len(tgt) // 4
        T = struct.unpack('<%dI' % n, tgt)
        per = []
        for b in g['bases']:
            if len(b['img']) != len(tgt):
                C.die('base %s: size %d differs from target %s (%d)'
                      % (b['name'], len(b['img']), g['name'], len(tgt)))
            B = struct.unpack('<%dI' % n, b['img'])
            d = [B[i] != T[i] for i in range(n)]
            runs, i = [], 0
            while i < n:                                 # runs of differing words, 1-word gaps bridged
                if d[i]:
                    j = i + 1
                    while j < n and (d[j] or (j + 1 < n and d[j + 1])):
                        j += 1
                    runs.append((i, j - i))
                    i = j
                else:
                    i += 1
            per.append((b['name'], C.fingerprint(b['img'])[1], runs, B))

        merged = []                                      # target words over the union of this group's runs
        for s0, e0 in sorted((s0, s0 + l) for _, _, rr, _ in per for s0, l in rr):
            if merged and s0 <= merged[-1][1]:
                merged[-1][1] = max(merged[-1][1], e0)
            else:
                merged.append([s0, e0])
        gpool, pstart = [], []
        for s0, e0 in merged:
            pstart.append(len(gpool))
            gpool.extend(T[s0:e0])
        mstarts = [m[0] for m in merged]
        pbase = len(pool)
        pool.extend(gpool)

        def pool_idx(w):
            k = bisect.bisect_right(mstarts, w) - 1
            return pbase + pstart[k] + w - merged[k][0]

        for name, sm, rr, B in per:
            first = len(tab['off'])
            img = list(B)
            for s0, l in rr:
                p0 = pool_idx(s0)
                tab['off'].append(s0 * 4); tab['len'].append(l); tab['pool_i'].append(p0)
                img[s0:s0 + l] = pool[p0:p0 + l]
            if tuple(img) != T:                          # self-check: the runs reproduce the target exactly
                C.die('base %s: patch runs do not reproduce target %s' % (name, g['name']))
            tab['size'].append(len(tgt)); tab['sum'].append(sm)
            tab['first'].append(first); tab['nrun'].append(len(rr)); tab['mod'].append(g['mod'])
            print('base %-7s target %-5s sum %08x: %4d runs, %6d words'
                  % (name, g['name'], sm, len(rr), sum(l for _, l in rr)))

        tab['size'].append(len(tgt)); tab['sum'].append(C.fingerprint(tgt)[1])
        tab['first'].append(len(tab['off'])); tab['nrun'].append(0); tab['mod'].append(g['mod'])
        print('target %-7s sum %08x: no runs (already the target)' % (g['name'], C.fingerprint(tgt)[1]))
    return tab, pool


def write_header(path, tab, pool, groups, names):
    nl = chr(10)
    targets = ', '.join('%s=%s' % (g['name'], C.sha(g['tgt'])[:16]) for g in groups)
    with open(path, 'w') as f:
        f.write('/* generated by tools/make_pldr.py: targets %s; bases %s + targets */'
                % (targets, ', '.join(names)) + nl)
        f.write('#define PAUSE_S %du%s#define NBASE %d%s#define NRUN %d%s#define NPOOL %d%s'
                % (PAUSE_S, nl, len(tab['sum']), nl, len(tab['off']), nl, len(pool), nl))
        for decl, vals, typ in (('base_size[NBASE]', ['0x%xu' % x for x in tab['size']], 'u32'),
                                ('base_sum[NBASE]', ['0x%08xu' % x for x in tab['sum']], 'u32'),
                                ('base_first[NBASE]', [str(x) for x in tab['first']], 'u32'),
                                ('base_nrun[NBASE]', [str(x) for x in tab['nrun']], 'u32'),
                                ('base_mod[NBASE]', [str(x) for x in tab['mod']], 'int'),
                                ('run_off[NRUN]', ['0x%x' % x for x in tab['off']], 'u32'),
                                ('run_len[NRUN]', [str(x) for x in tab['len']], 'u32'),
                                ('run_pool[NRUN]', [str(x) for x in tab['pool_i']], 'u32'),
                                ('pool[NPOOL]', ['0x%08x' % x for x in pool], 'u32')):
            f.write('static const %s %s = {%s};' % (typ, decl, ', '.join(vals)) + nl)


def parse_mod_spec(spec, defaults):
    """Parse PATH@LOAD[:SCRATCH[:SCRATCH_LEN]] (or plain PATH) into a mod blob record."""
    if not spec or spec == '-':
        return None
    if '@' in spec:
        path, rest = spec.rsplit('@', 1)
        parts = rest.split(':')
        load = int(parts[0], 0)
        scratch = int(parts[1], 0) if len(parts) > 1 else defaults['scratch']
        slen = int(parts[2], 0) if len(parts) > 2 else defaults['scratch_len']
    else:
        path = spec
        load, scratch, slen = defaults['load'], defaults['scratch'], defaults['scratch_len']
    if not os.path.exists(path):
        C.die('mod blob not found: %s' % path)
    blob = open(path, 'rb').read()
    if len(blob) % 4:
        C.die('mod blob %s size %d is not a multiple of 4' % (path, len(blob)))
    return {'blob': blob, 'load': load, 'scratch': scratch, 'scratch_len': slen, 'path': path}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--target-rbn', action='append', required=True, dest='target_rbns',
                    help='target unpacked .rbn (repeat once per firmware-line group)')
    ap.add_argument('--target-bin', action='append', required=True, dest='target_bins',
                    help='staged packed target file (paired with --target-rbn)')
    ap.add_argument('--target-name', action='append', default=[], dest='target_names',
                    help='optional short name/label per target group (e.g. D, E)')
    ap.add_argument('--target-mod', action='append', default=[], dest='target_mods',
                    help='per-target runtime blob PATH@LOAD[:SCRATCH[:LEN]], or - for none '
                         '(repeat paired with --target-rbn)')
    ap.add_argument('--out', required=True)
    ap.add_argument('--build', required=True, help='build number, shown on the unknown-firmware screen')
    ap.add_argument('--dump', help='a 4 MB SPI flash dump: run the emulator test')
    # legacy single-target mod options (build.py single-target path)
    ap.add_argument('--mod-blob', help='single-target runtime-placement blob; the loader copies it to --mod-load')
    ap.add_argument('--mod-load', default='0x80336f20', help='runtime blob load address (build.py passes the target value)')
    ap.add_argument('--mod-scratch', default='0x80345000', help='runtime scratch base the loader zeroes (build.py passes the target value)')
    ap.add_argument('--mod-scratch-len', default='0x800', help='runtime scratch bytes to zero')
    a = ap.parse_args()
    os.makedirs(BLD, exist_ok=True)

    nt = len(a.target_rbns)
    if len(a.target_bins) != nt:
        C.die('--target-bin must be given once per --target-rbn (%d vs %d)' % (len(a.target_bins), nt))
    if not a.target_names:
        a.target_names = ['target'] if nt == 1 else ['target%d' % i for i in range(nt)]
    if len(a.target_names) != nt:
        C.die('--target-name must be given once per --target-rbn (%d vs %d)' % (len(a.target_names), nt))
    if len(set(a.target_names)) != nt:
        C.die('--target-name labels must be unique')
    if a.target_mods and len(a.target_mods) != nt:
        C.die('--target-mod must be given once per --target-rbn (%d vs %d)' % (len(a.target_mods), nt))
    if a.mod_blob and a.target_mods:
        C.die('use either --mod-blob (single target) or --target-mod (per target), not both')
    if a.mod_blob and nt != 1:
        C.die('--mod-blob is single-target; use --target-mod once per --target-rbn')

    defaults = {'load': int(a.mod_load, 0), 'scratch': int(a.mod_scratch, 0),
                'scratch_len': int(a.mod_scratch_len, 0)}
    if a.mod_blob:
        if not os.path.exists(a.mod_blob):
            C.die('mod blob not found: %s' % a.mod_blob)
        blob = open(a.mod_blob, 'rb').read()
        if len(blob) % 4:
            C.die('mod blob %s size %d is not a multiple of 4' % (a.mod_blob, len(blob)))
        modspecs = [{'blob': blob, 'load': defaults['load'], 'scratch': defaults['scratch'],
                     'scratch_len': defaults['scratch_len'], 'path': a.mod_blob}]
    else:
        modspecs = [parse_mod_spec(s, defaults) for s in a.target_mods] if a.target_mods else [None] * nt

    groups = []
    for i in range(nt):
        tgt = open(a.target_rbns[i], 'rb').read()
        if struct.unpack_from('<I', tgt, 0x68)[0] != len(tgt):
            C.die('target %s: size word at 0x68 does not match' % a.target_rbns[i])
        groups.append({'name': a.target_names[i], 'tgt': tgt, 'bin': a.target_bins[i],
                       'modspec': modspecs[i], 'bases': []})

    all_bases = C.load_bases(BLD, 'patch')
    base_names = {b['name'] for b in all_bases}
    if base_names & set(a.target_names):
        C.die('target label collides with a base name: %s'
              % ', '.join(sorted(base_names & set(a.target_names))))
    sized = []
    for b in all_bases:
        matches = [g for g in groups if len(g['tgt']) == len(b['img'])]
        if not matches:
            print('skip base %s: unpacked size %d matches no target (%s)'
                  % (b['name'], len(b['img']), ', '.join('%s=%d' % (g['name'], len(g['tgt'])) for g in groups)))
            continue
        if len(matches) > 1:
            C.die('base %s size %d matches multiple targets (%s)'
                  % (b['name'], len(b['img']), ', '.join(g['name'] for g in matches)))
        matches[0]['bases'].append(b)
        sized.append(b)
    for i, g in enumerate(groups):
        if not g['bases']:
            C.die('no patch base has the same unpacked size as target %s (%s)'
                  % (g['name'], a.target_rbns[i]))
    if not sized:
        C.die('no patch base matches any target')

    mods = []
    for g in groups:
        if g['modspec'] is not None:
            g['mod'] = len(mods)
            mods.append(g['modspec'])
        else:
            g['mod'] = -1

    tab, pool = patch_tables(groups)
    write_header(os.path.join(BLD, 'bases.h'), tab, pool, groups, [b['name'] for b in sized])
    C.write_mod_header(os.path.join(BLD, 'mod.h'), mods)
    for g in groups:
        if g['mod'] >= 0:
            m = mods[g['mod']]
            print('runtime blob for %s: %d bytes -> 0x%08x, scratch 0x%08x (%d B)'
                  % (g['name'], len(m['blob']), m['load'], m['scratch'], m['scratch_len']))

    sg, _ = C.make_screens(BLD, [('Unknown firmware', '')], [C.UNKNOWN_MAX],
                           heading='FW %s patch-loader' % a.build, note='Not patched.')
    text, sym = C.compile_card(BLD, ['PATCH'])
    img = C.write_image(text, sym, a.out)
    print('patch-loader %s: %d bytes, %d bases + %d targets, %d runs, pool %d words, %d runtime mods'
          % (a.out, len(img), len(sized), len(groups), len(tab['off']), len(pool), len(mods)))

    if a.dump:
        # One expected target image per group; the emulator applies each group's runtime mod/scratch.
        tpaths = {}
        for g in groups:
            fn = 'target.rbn' if nt == 1 else 'target-%s.rbn' % ''.join(
                c if c.isalnum() or c in '-_' else '_' for c in g['name'])
            tp = os.path.join(BLD, fn)
            open(tp, 'wb').write(g['tgt'])
            tpaths[g['name']] = tp
        cases, case_mods, mod_args = [], {}, []
        for g in groups:
            tp = tpaths[g['name']]
            for b in g['bases']:
                cases.append('%s=%s=%s' % (b['name'], b['path'], tp))
                if g['mod'] >= 0:
                    case_mods[b['name']] = mods[g['mod']]
            cases.append('%s=%s=%s' % (g['name'], g['bin'], tp))
            if g['mod'] >= 0:
                case_mods[g['name']] = mods[g['mod']]
        for name, m in case_mods.items():
            mod_args += ['mod=%s:%s@0x%x' % (name, m['path'], m['load']),
                         'modscratch=%s:0x%x:0x%x' % (name, m['scratch'], m['scratch_len'])]
        own = [b['name'] for g in groups for b in g['bases'] if b['name'] in OWN_TESTS]
        unknown_b = next((g['bases'][-1] for g in groups if g['mod'] >= 0 and g['bases']), sized[-1])
        print(C.run([sys.executable, os.path.join(C.ROOT, 'tools', 'emu_pldr.py'), a.out, a.dump,
                     'halt=%x' % sym['halt'], 'sg=' + os.path.join(BLD, 'splashgen.pkl'),
                     'unknown=%s=%x' % (unknown_b['path'], unknown_b['splash']),
                     'own=' + ','.join(own)] + mod_args + cases).strip())
    else:
        print('emulator test skipped (no -Dump)')
    print('PLDR_BASES=' + ','.join(b['name'] for b in sized))


if __name__ == '__main__':
    main()
