#!/usr/bin/env python3
"""build.py - cross-platform, target-aware build for the Kodak Reels firmware mods.

Pipeline:
  0. unpack the target's packed base -> its .rbn (first run only, pure Python)
  1. compile + link src/osdmenu.c        (mipsel-linux-gnu-gcc / ld; via WSL on Windows)
  2. splice into the target base + patch (tools/osd_build.py -> build/<target>/vd-osd.rbn)
  3. checksum + BCL1 pack                 (tools/ntk.py + bcl_lz.py -> build/<target>/vd-osd.bcl)
  4. stage                                (out/<target>/build-<N>/FWDV280.BIN + manifest.txt)
  5. optional card file                   (target-dependent: patch-loader, or full image)

Examples:
  python3 build.py --build 295 --date 2026-11-22                 # Type D (default)
  python3 build.py --target type-e --build 1 --no-mod             # Type E splash-only test image
  python3 build.py --target type-e --build 1 --no-mod --card      # ...also stage FW96658T.BIN
  python3 build.py --target type-e --build 2 --card --dump x.bin  # Type E mod, high-RAM runtime loader
  python3 build.py --target type-d-stock --build 1                # Type D on Kodak's stock .302 base
"""
import argparse
import datetime
import hashlib
import importlib
import os
import re
import shutil
import subprocess
import sys

sys.dont_write_bytecode = True

ROOT = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(ROOT, 'tools')
sys.path.insert(0, ROOT)
sys.path.insert(0, TOOLS)
import ntk  # noqa: E402

CFLAGS = (
    '-march=mips32 -EL -ffreestanding -nostdlib -nodefaultlibs '
    '-fomit-frame-pointer -fno-stack-protector -Os -mno-abicalls -fno-pic -fno-reorder-blocks'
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


def load_target(name):
    try:
        return importlib.import_module('targets.' + name.replace('-', '_'))
    except ImportError as e:
        die(f"unknown target '{name}' ({e})")


def linker_flags(target):
    flags = f'-EL -Ttext=0x{target.TEXT_ADDR:08x} -e 0x{target.ENTRY:08x}'
    for name, addr in target.DEFSYMS.items():
        flags += f' --defsym {name}=0x{addr:08x}'
    return flags


def main():
    ap = argparse.ArgumentParser(description='Build a Kodak Reels firmware mod for one target.')
    ap.add_argument('--target', default='type-d', help="target module, e.g. type-d, type-d-stock or type-e (default: type-d)")
    ap.add_argument('--build', type=int, required=True, help='Build number shown on screen as FW <N>')
    ap.add_argument('--resolution', choices=('std', 'native'), default=None,
                    help="encode size; the default is the target's DEFAULT_RES (std, or native for type-d-stock)")
    ap.add_argument('--bitrate', choices=('x1', 'x2', 'x4'), default='x4',
                    help='Static bitrate (only used with --no-hooks)')
    ap.add_argument('--no-mod', action='store_true',
                    help='Assets only: apply constant patches + splash, skip the compiled mod and hooks')
    ap.add_argument('--no-hooks', action='store_true', help='Diagnostic: splice the mod but never call it')
    ap.add_argument('--no-splash', action='store_true', help="Keep the target's original start-up image(s)")
    ap.add_argument('--date', default=datetime.date.today().isoformat(),
                    help='Splash build date YYYY-MM-DD (default: today)')
    ap.add_argument('--card', action='store_true',
                    help='Also stage a card file (patch-loader for type-d/type-d-stock; full image for a type-e --no-mod build, runtime loader for a type-e mod build)')
    ap.add_argument('--dump', default='', help='With --card on a patch-loader target: emulator test against this SPI flash dump')
    ap.add_argument('--out', default='', help='Output directory (default: out/<target>/build-<N>)')
    ap.add_argument('--legacy-pack', action='store_true',
                    help='Windows only: pack with bin/ntkcalcVS.exe + bin/bfc4ntkVS.exe')
    a = ap.parse_args()

    if not re.match(r'^\d{4}-\d{2}-\d{2}$', a.date):
        die('--date must be YYYY-MM-DD')

    target = load_target(a.target)
    res = a.resolution or getattr(target, 'DEFAULT_RES', 'std')
    res_def_width = 1600 if res == 'std' else 1728
    no_mod = a.no_mod
    runtime = not no_mod and getattr(target, 'RUNTIME_LOAD', None) is not None
    if runtime and target.CARD_MODE != 'full-image':
        die(f"{target.NAME}: unexpected CARD_MODE '{target.CARD_MODE}' for a runtime mod")
    if no_mod and target.TEXT_ADDR is not None:
        # Allowed for any target: a no-code build is useful for bisecting and for asset tests.
        pass
    if not no_mod and target.TEXT_ADDR is None:
        die(f"{target.NAME} has no code layout yet; build it with --no-mod for now")

    base_rbn = os.path.join(ROOT, target.BASE_RBN)
    base_bin = os.path.join(ROOT, target.BASE_BIN)
    if not os.path.exists(base_rbn):
        if not os.path.exists(base_bin):
            die(f"no base firmware at {target.BASE_RBN} or {target.BASE_BIN} -- see the target's base/README.md")
        step(f'0/4 unpack {target.BASE_BIN} -> {target.BASE_RBN}')
        raw = ntk.unpack(open(base_bin, 'rb').read())
        os.makedirs(os.path.dirname(base_rbn), exist_ok=True)
        with open(base_rbn, 'wb') as f:
            f.write(raw)

    bld = os.path.join(ROOT, 'build', target.BUILD_SUBDIR)
    os.makedirs(bld, exist_ok=True)
    bld_rel = os.path.relpath(bld, ROOT).replace(os.sep, '/')

    # 1) compile + link
    if no_mod:
        step('1/4 compile + link (skipped: --no-mod)')
    else:
        step('1/4 compile + link')
        cfg_inc = f'-include {target.CFG_HEADER} ' if getattr(target, 'CFG_HEADER', None) else ''
        run_toolchain(
            f'mipsel-linux-gnu-gcc -DFW_BUILD={a.build} -DRES_DEF_WIDTH={res_def_width} {cfg_inc}{CFLAGS} -c src/osdmenu.c -o {bld_rel}/osd.o && '
            f'mipsel-linux-gnu-ld {linker_flags(target)} -o {bld_rel}/osd.elf {bld_rel}/osd.o'
        )

    # 2) splice + patch (or assets only)
    step('2/4 splice + patch' if not no_mod else '2/4 patch assets')
    env = os.environ.copy()
    env['KODAK_TARGET'] = target.NAME
    env['KODAK_ELF'] = os.path.join(bld, 'osd.elf')
    env['KODAK_BASE'] = base_rbn
    env['KODAK_OUT'] = os.path.join(bld, 'vd-osd.rbn')
    env['KODAK_MOD_BLOB'] = os.path.join(bld, 'mod.bin')
    env['KODAK_NO_MOD'] = '1' if no_mod else '0'
    env['KODAK_RES'] = res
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
    print(f'packed {bld_rel}/vd-osd.bcl ({os.path.getsize(bcl_path)} bytes, {packer_name})')

    # 4) stage
    step('4/4 stage')
    if a.out:
        out_dir = a.out
    else:
        out_dir = os.path.join(ROOT, 'out', target.STAGE_SUBDIR, f'build-{a.build}')
    os.makedirs(out_dir, exist_ok=True)
    if runtime:
        # The packed image has hooks that point into high RAM (no code in the image), so it must
        # never be flashed. Stage it for inspection under a name the bootloader does not boot.
        out_bin = os.path.join(out_dir, 'vd-osd-hooks.bcl')
        shutil.copyfile(bcl_path, out_bin)
        print(f'staged -> {out_bin} (hook image, NOT for flashing)')
    else:
        out_bin = os.path.join(out_dir, 'FWDV280.BIN')
        shutil.copyfile(bcl_path, out_bin)
        print(f'staged -> {out_bin}')
    if a.no_splash:
        splash = 'original'
    elif hasattr(target, 'SPLASH_LABEL'):
        splash = target.SPLASH_LABEL
    else:
        splash = f'FW {a.build}, {a.date}'
    manifest_lines = [
        f'Target={target.NAME}',
        f'Build={a.build}',
        f'Resolution={res}',
        f'NoMod={no_mod}',
        f'NoHooks={a.no_hooks}',
        f'Splash={splash}',
        f'Packer={packer_name}',
        f'SourceSHA256={sha256_file(os.path.join(ROOT, "src", "osdmenu.c"))}',
        f'RawSHA256={sha256_file(rbn_path)}',
        f'{"HookImageSHA256" if runtime else "FirmwareSHA256"}={sha256_file(out_bin)}',
        f'Date={datetime.datetime.now().astimezone().isoformat()}',
    ]
    if runtime:
        manifest_lines.insert(7, 'Flashable=no')
    manifest_path = os.path.join(out_dir, 'manifest.txt')
    with open(manifest_path, 'w', encoding='utf-8') as f:
        f.write('\n'.join(manifest_lines) + '\n')

    # 5) card file (optional, implied for runtime placement)
    if a.card or runtime:
        step('5/5 card file')
        if target.CARD_MODE == 'full-image' and not runtime:
            if a.dump:
                die('--dump is only supported for patch-loader targets')
            out_card = os.path.join(out_dir, 'FW96658T.BIN')
            shutil.copyfile(out_bin, out_card)
            extra = [
                'CardMode=full-image',
                f'CardSHA256={sha256_file(out_card)}',
                'CardEmulatorTest=n/a',
            ]
            with open(manifest_path, 'a', encoding='utf-8') as f:
                f.write('\n'.join(extra) + '\n')
            print(f'staged -> {out_card}')
        else:
            if a.dump and not os.path.exists(a.dump):
                die(f'--dump {a.dump} not found')
            out_card = os.path.join(out_dir, 'FW96658T.BIN')
            pargs = [
                sys.executable, os.path.join(TOOLS, 'make_pldr.py'),
                '--target-rbn', rbn_path,
                '--target-bin', bcl_path,
                '--out', out_card,
                '--build', str(a.build),
            ]
            if runtime:
                pargs += [
                    '--mod-blob', os.path.join(bld, 'mod.bin'),
                    '--mod-load', f'0x{target.RUNTIME_LOAD:08x}',
                    '--mod-scratch', f'0x{target.SCRATCH_BASE:08x}',
                    '--mod-scratch-len', f'0x{getattr(target, "SCRATCH_LEN", 0x800):08x}',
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
                f'CardMode={"runtime" if runtime else "patch-loader"}',
                f'CardSHA256={sha256_file(out_card)}',
                f'CardBases={card_bases}',
                f'CardEmulatorTest={"passed" if a.dump else "skipped"}',
            ]
            if runtime:
                extra += [
                    f'ModLoad=0x{target.RUNTIME_LOAD:08x}',
                    f'ModScratch=0x{target.SCRATCH_BASE:08x}',
                    f'ModScratchLen=0x{getattr(target, "SCRATCH_LEN", 0x800):08x}',
                ]
            with open(manifest_path, 'a', encoding='utf-8') as f:
                f.write('\n'.join(extra) + '\n')
            print(f'staged -> {out_card}')

    print(f'\nBUILD OK: {target.DISPLAY} FW {a.build}')


if __name__ == '__main__':
    main()
