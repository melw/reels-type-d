"""dumpdiff.py - compare 4 MB SPI flash dumps and say which region each difference is in.

  python3 tools/dumpdiff.py old.bin new.bin
  python3 tools/dumpdiff.py old.bin new.bin --ignore 0x3fd000-0x3fd700
  python3 tools/dumpdiff.py a.bin b.bin c.bin --json
  python3 tools/dumpdiff.py a.bin b.bin --unpack

The first file is the reference; every other file is compared against it.

Layout used for the classification (same as docs/TECHNICAL.md):
  loader    0x000000-0x004000   stage 1 + its body
  app       0x004000-app_end    packed BCL1 firmware (app_end comes from its header)
  post-app  app_end-0x3f0000    unused/padding and any trailing data
  config    0x3f0000-0x400000   NVM/settings/calibration, written by the firmware at runtime
    settings  0x3fd000-0x3fd700 the counters/image settings that drift during normal use

Two dumps of the same build are not expected to be byte-identical after the unit has been used: the
firmware saves settings and counters in the config block.  Mask that block with --ignore when checking
the dumper's read path, or just read the region summary.

Exit status: 0 = no differences outside ignored ranges, 1 = differences, 2 = error.
"""
import argparse
import hashlib
import json
import os
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bcl_lz import lz_decompress  # noqa: E402

FLASH_SIZE = 0x400000
LOADER_END = 0x004000
CONFIG_START = 0x3F0000
APP_OFF = 0x004000
SETTINGS = (0x3FD000, 0x3FD700)

REGION_NAMES = ('loader', 'app', 'post-app', 'config/settings', 'config/other')


def die(msg):
    sys.exit('ERROR: ' + msg)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def app_header(data):
    """(usz, csz, end) of the packed app at 0x4000, or None if it is not a valid BCL1 block."""
    if data[APP_OFF:APP_OFF + 4] != b'BCL1' or len(data) < APP_OFF + 16:
        return None
    usz, csz = struct.unpack('>II', data[APP_OFF + 8:APP_OFF + 16])
    end = APP_OFF + 16 + csz
    if end > len(data):
        return None
    return usz, csz, end


def unpack_app(data):
    h = app_header(data)
    if h is None:
        die('no valid BCL1 app block at 0x%x' % APP_OFF)
    usz, csz, _ = h
    return lz_decompress(data[APP_OFF + 16:APP_OFF + 16 + csz], usz)


def code_of(img):
    """The code shown by the probe/dumper: word sum + low 24 bits of the unpacked size."""
    n = len(img) // 4
    s = sum(struct.unpack('<%dI' % n, img[:n * 4])) & 0xffffffff
    return '%08X%06X' % (s, len(img) & 0xffffff)


def parse_range(text):
    """'0x3fd000-0x3fd700', '0x3fd000:0x3fd700', '0x3fd000+0x700' or a single offset."""
    t = text.strip().replace(':', '-')
    try:
        if '+' in t:
            a, n = t.split('+', 1)
            v = int(a, 0)
            return v, v + int(n, 0)
        if '-' in t[1:]:
            i = t.index('-', 1)
            return int(t[:i], 0), int(t[i + 1:], 0)
        v = int(t, 0)
        return v, v + 1
    except ValueError:
        die('bad range %r (use e.g. 0x3fd000-0x3fd700)' % text)


def in_ranges(off, ranges):
    return any(a <= off < b for a, b in ranges)


def diff_runs(a, b, lo, hi):
    """Contiguous runs where a and b differ in [lo, hi) as (start, end)."""
    runs = []
    i = lo
    while i < hi:
        if a[i] == b[i]:
            i += 1
            continue
        s = i
        while i < hi and a[i] != b[i]:
            i += 1
        runs.append((s, i))
    return runs


def region_of(off, app_end):
    if off < LOADER_END:
        return 'loader'
    if off < app_end:
        return 'app'
    if off < CONFIG_START:
        return 'post-app'
    if SETTINGS[0] <= off < SETTINGS[1]:
        return 'config/settings'
    return 'config/other'


def fmt_hex(n):
    return '0x%06x' % n


def load(path):
    with open(path, 'rb') as f:
        return f.read()


def describe(path, data, size):
    h = app_header(data)
    if len(data) != size:
        print('WARNING: %s is %d bytes, expected %d' % (path, len(data), size), file=sys.stderr)
    return {
        'path': path,
        'size': len(data),
        'sha256': sha256(data),
        'app': None if h is None else {'usz': h[0], 'csz': h[1], 'end': h[2]},
    }


def compare(ref_path, ref, other_path, other, ignores, max_runs, unpack):
    if len(ref) != len(other):
        print('WARNING: %s and %s differ in size (%d vs %d); comparing the common prefix'
              % (ref_path, other_path, len(ref), len(other)), file=sys.stderr)
    n = min(len(ref), len(other))
    h_ref, h_other = app_header(ref), app_header(other)
    # Use the longer app end so that the extra bytes of a newer/larger build are still called "app",
    # not "post-app".  For two dumps of the same build both ends are the same.
    app_end = min(max(h_ref[2], h_other[2]), n) if h_ref and h_other else min(n, CONFIG_START)

    runs = diff_runs(ref, other, 0, n)
    regions = {name: {'bytes': 0, 'runs': 0} for name in REGION_NAMES}
    for s, e in runs:
        touched = set()
        for off in range(s, e):
            name = region_of(off, app_end)
            regions[name]['bytes'] += 1
            touched.add(name)
        for name in touched:
            regions[name]['runs'] += 1

    total = sum(e - s for s, e in runs)
    kept_bytes = sum(1 for s, e in runs for o in range(s, e) if not in_ranges(o, ignores))
    ignored_bytes = total - kept_bytes

    shown = []
    for s, e in runs:
        pos = s
        while pos < e:
            q = pos
            masked = in_ranges(pos, ignores)
            while q < e and in_ranges(q, ignores) == masked:
                q += 1
            if not masked and len(shown) < max_runs:
                shown.append({'offset': pos, 'length': q - pos,
                              'ref': ref[pos:q].hex(), 'other': other[pos:q].hex()})
            pos = q

    result = {
        'ref': ref_path,
        'other': other_path,
        'sizes': [len(ref), len(other)],
        'app_end': app_end,
        'app_headers': [None if h is None else {'usz': h[0], 'csz': h[1], 'end': h[2]}
                        for h in (h_ref, h_other)],
        'regions': regions,
        'total_bytes': total,
        'ignored_bytes': ignored_bytes,
        'effective_bytes': kept_bytes,
        'runs': shown,
        'unpacked': None,
    }
    if unpack:
        try:
            ir, io = unpack_app(ref), unpack_app(other)
            result['unpacked'] = {
                'ref': {'size': len(ir), 'code': code_of(ir), 'sha256': sha256(ir)},
                'other': {'size': len(io), 'code': code_of(io), 'sha256': sha256(io)},
            }
        except SystemExit:
            result['unpacked'] = None
    result['verdict'] = verdict(result)
    return result


def verdict(result):
    r = result['regions']
    if result['effective_bytes'] == 0:
        return 'identical outside ignored ranges' if result['total_bytes'] else 'identical'
    immutable = r['loader']['bytes'] + r['app']['bytes'] + r['post-app']['bytes']
    if immutable == 0:
        return 'same bootloader/app; %d config byte(s) differ' % result['effective_bytes']
    if r['loader']['bytes'] == 0 and r['app']['bytes'] == 0:
        return 'same bootloader/app; %d byte(s) differ in post-app/config' % result['effective_bytes']
    if r['loader']['bytes'] == 0:
        return 'different app (%d app byte(s)); loader identical' % r['app']['bytes']
    return ('different loader and app (%d loader, %d app byte(s))'
            % (r['loader']['bytes'], r['app']['bytes']))


def print_pair(ref_path, other_path, result):
    print()
    print('%s  vs  %s' % (ref_path, other_path))
    print('  sizes: %d / %d' % tuple(result['sizes']))
    for label, h in zip(('ref', 'other'), result['app_headers']):
        if h:
            print('  %-5s app: BCL1 usz=0x%X csz=0x%X end=%s'
                  % (label, h['usz'], h['csz'], fmt_hex(h['end'])))
    print('  %-16s %10s %6s' % ('region', 'bytes', 'runs'))
    for name in REGION_NAMES:
        v = result['regions'][name]
        print('  %-16s %10d %6d' % (name, v['bytes'], v['runs']))
    print('  total: %d byte(s), %d ignored, %d effective'
          % (result['total_bytes'], result['ignored_bytes'], result['effective_bytes']))
    if result['runs']:
        print('  first differences:')
        for r in result['runs']:
            print('    %s  %s -> %s' % (fmt_hex(r['offset']), r['ref'], r['other']))
        if result['effective_bytes'] > sum(r['length'] for r in result['runs']):
            print('    ... (%d more byte(s) not shown)'
                  % (result['effective_bytes'] - sum(r['length'] for r in result['runs'])))
    if result['unpacked']:
        u = result['unpacked']
        print('  unpacked app: ref %d B code %s' % (u['ref']['size'], u['ref']['code']))
        print('                other %d B code %s' % (u['other']['size'], u['other']['code']))
        if u['ref']['sha256'] != u['other']['sha256']:
            print('                (unpacked app differs)')
    print('  verdict: %s' % result['verdict'])


def main():
    ap = argparse.ArgumentParser(description='Compare 4 MB SPI flash dumps by region.')
    ap.add_argument('files', nargs='+', help='reference dump, then one or more dumps to compare')
    ap.add_argument('--size', type=lambda s: int(s, 0), default=FLASH_SIZE,
                    help='expected size in bytes (default 0x400000)')
    ap.add_argument('--ignore', action='append', default=[], metavar='RANGE',
                    help='ignore a byte range, e.g. 0x3fd000-0x3fd700 (repeatable)')
    ap.add_argument('--max-runs', type=int, default=20,
                    help='differences to show per pair (default 20)')
    ap.add_argument('--unpack', action='store_true',
                    help='also unpack both apps and print size + code')
    ap.add_argument('--json', action='store_true', help='machine-readable output')
    a = ap.parse_args()

    if len(a.files) < 2:
        die('give a reference dump and at least one dump to compare')
    ignores = [parse_range(s) for s in a.ignore]

    data = []
    for p in a.files:
        if not os.path.isfile(p):
            die('no such file: %s' % p)
        data.append(load(p))

    files = [describe(p, d, a.size) for p, d in zip(a.files, data)]
    comparisons = [compare(a.files[0], data[0], a.files[i], data[i], ignores,
                           a.max_runs, a.unpack) for i in range(1, len(data))]

    if a.json:
        print(json.dumps({'files': files, 'comparisons': comparisons}, indent=2))
    else:
        for f in files:
            print('%s  %d B  sha256 %s' % (f['path'], f['size'], f['sha256']))
            if f['app']:
                print('  app: usz=0x%X csz=0x%X end=%s'
                      % (f['app']['usz'], f['app']['csz'], fmt_hex(f['app']['end'])))
        for i, r in enumerate(comparisons, 1):
            print_pair(a.files[0], a.files[i], r)

    rc = 1 if any(r['effective_bytes'] for r in comparisons) else 0
    if not a.json:
        print()
        if all(r['total_bytes'] == 0 for r in comparisons):
            print('RESULT: identical')
        else:
            print('RESULT: %s' % ('differences outside ignored ranges' if rc else
                                  'identical outside ignored ranges'))
    return rc


if __name__ == '__main__':
    try:
        sys.exit(main())
    except KeyboardInterrupt:
        sys.exit(130)
