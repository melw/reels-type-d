#!/usr/bin/env python3
"""build.py - cross-platform build script for the Kodak Reels Type D firmware mod.

Pipeline:
  0. unpack base/FWDV280.BIN -> base/vd-FWDV280-D.rbn (first run only, pure Python)
  1. compile + link src/osdmenu.c   (mipsel-linux-gnu-gcc / ld; via WSL on Windows)
  2. splice into base + patch       (tools/osd_build.py -> build/vd-osd.rbn)
  3. checksum + BCL1 pack           (tools/ntk.py + bcl_lz.py -> build/vd-osd.bcl)
  4. stage                          (out/build-<N>/FWDV280.BIN + manifest.txt)
  5. optional: patch-loader         (--card: tools/make_pldr.py -> out/build-<N>/FW96658T.BIN)

Examples:
  python3 build.py --build 295 --date 2026-11-22
  python3 build.py --build 296 --card --dump ../dumps/kodak_D_K2225_flash_20261115.bin
"""
import argparse
import datetime
import hashlib
import os
import re
import shutil
import subprocess
import sys

sys.dont_write_bytecode = True

ROOT = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(ROOT, 'tools')
sys.path.insert(0, TOOLS)
import ntk  # noqa: E402

CFLAGS = (
    '-march=mips32 -EL -ffreestanding -nostdlib -nodefaultlibs '
    '-fomit-frame-pointer -fno-stack-protector -Os -mno-abicalls -fno-pic -fno-reorder-blocks'
)
LFLAGS = (
    '-EL -Ttext=0x8034116c -e 0x8034116c '
    '--defsym orig=0x802b7b7c --defsym resolve=0x80006500 '
    '--defsym set_exp=0x801df99c --defsym set_gain=0x801df88c '
    '--defsym ae_calc=0x801e4854 --defsym fa_apply=0x8011eaa0 '
    '--defsym fa_set_x=0x801263a8 --defsym fa_set_y=0x8012640c'
)


def step(msg):
    print(f'\n=== {msg} ===')


def die(msg):
    sys.exit(f'ERROR: {msg}')


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest().upper()


def run_checked(cmd, cwd=ROOT, env=None, capture=False):
    r = subprocess.run(cmd, cwd=cwd, env=env, text=True, capture_output=capture)
    if r.returncode != 0:
        if capture:
            if r.stdout:
                print(r.stdout)
            if r.stderr:
                print(r.stderr, file=sys.stderr)
        die(f'command failed (exit {r.returncode}): {" ".join(cmd)}')
    return r.stdout if capture else ''


def run_toolchain(cmd_str):
    if os.name == 'nt':
        wsl_root = run_checked(
            ['wsl.exe', 'wslpath', '-a', ROOT.replace('\\', '/')], capture=True
        ).strip()
        if not wsl_root:
            die('WSL not available (wsl.exe wslpath failed)')
        run_checked(['wsl.exe', 'bash', '-c', f"cd '{wsl_root}' && {cmd_str}"])
    else:
        run_checked(['bash', '-c', cmd_str], cwd=ROOT)


def main():
    ap = argparse.ArgumentParser(description='Build Kodak Reels Type D custom firmware.')
    ap.add_argument('--build', type=int, required=True, help='Build number shown on screen as FW <N>')
    ap.add_argument('--resolution', choices=('std', 'native'), default='std')
    ap.add_argument('--bitrate', choices=('x1', 'x2', 'x4'), default='x4',
                    help='Static bitrate (only used with --no-hooks)')
    ap.add_argument('--no-hooks', action='store_true', help='Diagnostic: constant patches only')
    ap.add_argument('--no-splash', action='store_true', help='Keep original "Type D - WIP" boot splash')
    ap.add_argument('--date', default=datetime.date.today().isoformat(),
                    help='Splash build date YYYY-MM-DD (default: today)')
    ap.add_argument('--card', action='store_true', help='Also build patch-loader FW96658T.BIN')
    ap.add_argument('--dump', default='', help='With --card: emulator test against this SPI flash dump')
    ap.add_argument('--out', default='', help='Output directory (default: out/build-<N>)')
    ap.add_argument('--legacy-pack', action='store_true',
                    help='Windows only: pack with bin/ntkcalcVS.exe + bin/bfc4ntkVS.exe')
    a = ap.parse_args()

    if not re.match(r'^\d{4}-\d{2}-\d{2}$', a.date):
        die('--date must be YYYY-MM-DD')

    base_rbn = os.path.join(ROOT, 'base', 'vd-FWDV280-D.rbn')
    base_bin = os.path.join(ROOT, 'base', 'FWDV280.BIN')
    if not os.path.exists(base_rbn):
        if not os.path.exists(base_bin):
            die('no base firmware in base/ - see base/README.md')
        step('0/4 unpack base/FWDV280.BIN -> base/vd-FWDV280-D.rbn')
        raw = ntk.unpack(open(base_bin, 'rb').read())
        with open(base_rbn, 'wb') as f:
            f.write(raw)

    bld = os.path.join(ROOT, 'build')
    os.makedirs(bld, exist_ok=True)

    # 1) compile + link
    step('1/4 compile + link')
    run_toolchain(
        f'mipsel-linux-gnu-gcc -DFW_BUILD={a.build} {CFLAGS} -c src/osdmenu.c -o build/osd.o && '
        f'mipsel-linux-gnu-ld {LFLAGS} -o build/osd.elf build/osd.o'
    )

    # 2) splice + patch
    step('2/4 splice + patch')
    env = os.environ.copy()
    env['KODAK_RES'] = a.resolution
    env['KODAK_BR'] = a.bitrate
    env['KODAK_NOHOOKS'] = '1' if a.no_hooks else '0'
    env['KODAK_BUILD'] = str(a.build)
    env['KODAK_DATE'] = a.date
    env['KODAK_SPLASH'] = '0' if a.no_splash else '1'
    run_checked([sys.executable, os.path.join(TOOLS, 'osd_build.py')], env=env)

    # 3) checksum + pack
    step('3/4 pack')
    rbn_path = os.path.join(bld, 'vd-osd.rbn')
    bcl_path = os.path.join(bld, 'vd-osd.bcl')
    if a.legacy_pack:
        if os.name != 'nt':
            die('--legacy-pack is only supported on Windows')
        ntkcalc = os.path.join(ROOT, 'bin', 'ntkcalcVS.exe')
        bfc = os.path.join(ROOT, 'bin', 'bfc4ntkVS.exe')
        for p in (ntkcalc, bfc):
            if not os.path.exists(p):
                die(f'{p} missing - see bin/README.md')
        run_checked([ntkcalc, '-cw', 'vd-osd.rbn'], cwd=bld, capture=True)
        run_checked([bfc, '-c', 'vd-osd.rbn', 'vd-osd.bcl'], cwd=bld, capture=True)
        run_checked([ntkcalc, '-cw', 'vd-osd.bcl'], cwd=bld, capture=True)
        packer_name = 'bfc4ntkVS+ntkcalcVS'
    else:
        rbn = bytearray(open(rbn_path, 'rb').read())
        ntk.fix_image(rbn)
        with open(rbn_path, 'wb') as f:
            f.write(rbn)
        bcl = ntk.pack(rbn, name='vd-osd.rbn')
        if len(bcl) > 0x400000 - 0x4000:
            die(f'packed image {len(bcl)} bytes exceeds 4 MB SPI flash limit ({0x400000 - 0x4000} bytes)')
        with open(bcl_path, 'wb') as f:
            f.write(bcl)
        packer_name = 'ntk.py+bcl_lz.py'
    print(f'packed build/vd-osd.bcl ({os.path.getsize(bcl_path)} bytes, {packer_name})')

    # 4) stage
    step('4/4 stage')
    out_dir = a.out if a.out else os.path.join(ROOT, 'out', f'build-{a.build}')
    os.makedirs(out_dir, exist_ok=True)
    out_bin = os.path.join(out_dir, 'FWDV280.BIN')
    shutil.copyfile(bcl_path, out_bin)
    manifest_lines = [
        f'Build={a.build}',
        f'Resolution={a.resolution}',
        f'NoHooks={a.no_hooks}',
        f'Splash={"original" if a.no_splash else f"FW {a.build}, {a.date}"}',
        f'Packer={packer_name}',
        f'SourceSHA256={sha256_file(os.path.join(ROOT, "src", "osdmenu.c"))}',
        f'RawSHA256={sha256_file(rbn_path)}',
        f'FirmwareSHA256={sha256_file(out_bin)}',
        f'Date={datetime.datetime.now().astimezone().isoformat()}',
    ]
    manifest_path = os.path.join(out_dir, 'manifest.txt')
    with open(manifest_path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(manifest_lines) + '\n')
    print(f'staged -> {out_bin}')

    # 5) patch-loader (optional)
    if a.card:
        step('5/5 patch-loader (run from card)')
        if a.dump and not os.path.exists(a.dump):
            die(f'--dump {a.dump} not found')
        out_card = os.path.join(out_dir, 'FW96658T.BIN')
        pargs = [
            sys.executable, os.path.join(TOOLS, 'make_pldr.py'),
            '--target-rbn', rbn_path,
            '--target-bin', out_bin,
            '--out', out_card,
            '--build', str(a.build),
        ]
        if a.dump:
            pargs += ['--dump', a.dump]
        plog = run_checked(pargs, capture=True)
        print(plog, end='' if plog.endswith('\n') else '\n')
        card_bases = ''
        for line in plog.splitlines():
            if line.startswith('PLDR_BASES='):
                card_bases = line[len('PLDR_BASES='):]
        extra = [
            f'CardSHA256={sha256_file(out_card)}',
            f'CardBases={card_bases}',
            f'CardEmulatorTest={"passed" if a.dump else "skipped"}',
        ]
        with open(manifest_path, 'a', encoding='utf-8') as f:
            f.write('\n'.join(extra) + '\n')
        print(f'staged -> {out_card}')

    print(f'\nBUILD OK: FW {a.build}')


if __name__ == '__main__':
    main()
