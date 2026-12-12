#!/usr/bin/env python3
"""extract_base.py - make a target base from a flash dump or a packed update file.

Examples:
  python3 tools/extract_base.py --dump dumps/DUMP_401.BIN --out targets/type_e/base/stock-401
  python3 tools/extract_base.py --bin  vendor/FWDV280-401.BIN --out targets/type_e/base/stock-401

Writes:
  <out>.BIN   the packed BCL1 app block (what the normal SD update/flash path uses)
  <out>.rbn   the unpacked image (what the build splices into)

The base is not committed (see .gitignore); keep a known-good dump/update as the source of truth.
"""
import argparse
import hashlib
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
sys.dont_write_bytecode = True
import ntk  # noqa: E402

FLASH_APP_OFF = 0x4000


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def find_bcl(data):
    for off in (0, FLASH_APP_OFF):
        if data[off:off + 4] == b'BCL1' and len(data) >= off + 16:
            import struct
            usz, csz = struct.unpack('>II', data[off + 8:off + 16])
            end = off + 16 + csz
            if end <= len(data):
                return off, usz, csz, end
    return None


def main():
    ap = argparse.ArgumentParser(description='Extract a build base from a flash dump or packed update.')
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument('--dump', help='full 4 MB SPI flash dump (app BCL1 block at 0x4000)')
    src.add_argument('--bin', help='packed app/update file (BCL1 block at offset 0)')
    ap.add_argument('--out', required=True, help='output base path without extension')
    ap.add_argument('--force', action='store_true', help='overwrite existing .BIN/.rbn')
    a = ap.parse_args()

    inp = a.dump or a.bin
    data = open(inp, 'rb').read()
    hit = find_bcl(data)
    if hit is None:
        sys.exit('ERROR: no valid BCL1 block at offset 0 or 0x4000')
    off, usz, csz, end = hit

    packed = data[off:end]
    raw = ntk.unpack(packed)
    if len(raw) != usz:
        sys.exit(f'ERROR: unpacked {len(raw)} bytes, header says {usz}')

    bin_path = a.out + '.BIN'
    rbn_path = a.out + '.rbn'
    for p in (bin_path, rbn_path):
        if os.path.exists(p) and not a.force:
            sys.exit(f'ERROR: {p} exists (use --force to overwrite)')
    os.makedirs(os.path.dirname(os.path.abspath(a.out)) or '.', exist_ok=True)
    open(bin_path, 'wb').write(packed)
    open(rbn_path, 'wb').write(raw)

    print(f'source: {inp} ({len(data)} bytes, BCL1 at 0x{off:x})')
    print(f'packed: {bin_path} ({len(packed)} bytes, sha256 {sha256(packed)})')
    print(f'raw:    {rbn_path} ({len(raw)} bytes, sha256 {sha256(raw)})')
    print('\nPut the raw SHA256 in the target module as BASE_SHA256.')


if __name__ == '__main__':
    main()
