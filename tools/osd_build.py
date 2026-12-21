#!/usr/bin/env python3
"""Splice the compiled mod into a target base firmware and apply that target's patch set.

The target (targets/type_d.py, targets/type_e.py, ...) owns the base image, the addresses, the
constant patches, the start-up splash and the hook sites. This file owns the order and the generic
placement/safety checks.

Inputs (relative to the repo root; override with env vars):
    build/osd.elf                 KODAK_ELF    compiled + linked mod (target build dir in build.py)
    <target base .rbn>            KODAK_BASE   the target's unpacked base -- see its base/README.md
Output:
    build/vd-osd.rbn              KODAK_OUT    patched, unpacked image (build.py then checksums + packs it)
Options:
    KODAK_TARGET   type-d | type-e            target module name (default type-d)
    KODAK_NO_MOD   1                          assets only: skip the mod entirely (splash/constant patches)
    KODAK_BR       x1 | x2 | x4               static bitrate, ONLY used if the bitrate hook is absent
    KODAK_RES      std | native               target-specific resolution option
    KODAK_NOHOOKS  1                          diagnostic: splice but never call the mod
    KODAK_FULL_IMAGE 1                        splice the mod into the image (no card loader)
    KODAK_ANYBASE  1                          skip the base SHA256 check (for porting)
    KODAK_BUILD    <N>                        build number for the boot splash (set by build.py)
    KODAK_DATE     YYYY-MM-DD                 build date for the boot splash (set by build.py)
    KODAK_SPLASH   0                          keep the target's original start-up image(s)

Every patch asserts the ORIGINAL instruction first, so a wrong base fails loudly at build time instead of
producing firmware that hangs at boot.
"""
import importlib
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)

from targets import common  # noqa: E402


def main():
    target_name = os.environ.get("KODAK_TARGET", "type-d")
    module_name = "targets." + target_name.replace("-", "_")
    try:
        target = importlib.import_module(module_name)
    except ImportError as e:
        common.die(f"unknown target '{target_name}' ({e})")

    elf = os.environ.get("KODAK_ELF", os.path.join(ROOT, "build", "osd.elf"))
    base = os.environ.get("KODAK_BASE", os.path.join(ROOT, target.BASE_RBN))
    out = os.environ.get("KODAK_OUT", os.path.join(ROOT, "build", target.BUILD_SUBDIR, "vd-osd.rbn"))
    mod_blob = os.environ.get("KODAK_MOD_BLOB", os.path.join(ROOT, "build", target.BUILD_SUBDIR, "mod.bin"))

    opts = {
        "res": os.environ.get("KODAK_RES") or getattr(target, "DEFAULT_RES", "std"),
        "br": os.environ.get("KODAK_BR", "x4"),
        "br_default": os.environ.get("KODAK_BR_DEFAULT") or getattr(target, "DEFAULT_BR", None),
        "fps_default": (int(os.environ["KODAK_FPS_DEFAULT"])
                        if os.environ.get("KODAK_FPS_DEFAULT")
                        else getattr(target, "FPS_DEFAULT", None)),
        "nohooks": os.environ.get("KODAK_NOHOOKS", "0"),
        "no_mod": os.environ.get("KODAK_NO_MOD", "0"),
        "full_image": os.environ.get("KODAK_FULL_IMAGE", "0"),
        "build": os.environ.get("KODAK_BUILD"),
        "date": os.environ.get("KODAK_DATE", ""),
        "splash": os.environ.get("KODAK_SPLASH", "1"),
    }

    if not os.path.exists(base):
        common.die(f"base firmware not found at {base} -- see the target's base/README.md")
    sha = common.sha256_file(base)
    if sha != target.BASE_SHA256 and os.environ.get("KODAK_ANYBASE") != "1":
        common.die(f"base SHA256 mismatch:\n  expected {target.BASE_SHA256}\n  found    {sha}\n"
                   "Every address in this mod is specific to that exact base -- see the target's base/README.md.")
    print(f"target: {target.NAME} ({target.DISPLAY})")
    print(f"base:   {os.path.basename(base)} (sha256 ok)")

    img = bytearray(open(base, "rb").read())

    # 1) target-specific constant patches + start-up splash
    target.constant_patches(img, opts)
    target.splash(img, opts)

    # 2) splice the mod and install its hooks
    if opts["no_mod"] == "1":
        print("no-mod: assets only, no compiled mod and no hooks")
    else:
        if target.TEXT_ADDR is None:
            common.die(f"{target.NAME} has no code layout yet (TEXT_ADDR is None)")
        if not os.path.exists(elf):
            common.die(f"{elf} not found -- run build.py (it compiles first)")
        placed, syms = common.parse_elf(elf)
        runtime = getattr(target, "RUNTIME_LOAD", None)
        if runtime is not None and opts["full_image"] != "1":
            # Runtime placement: the card loader copies the blob to RUNTIME_LOAD at boot and the
            # hooks below point into it. Nothing is spliced into the image itself (the target image
            # only has the cave cleared so the patch loader can reproduce it). RUNTIME_LOAD may be
            # in the cached image area (type-e) or in a separate arena.
            end = max(addr + len(body) for _, addr, body in placed)
            limit = getattr(target, "CODE_LIMIT", None)
            if limit is None:
                limit = getattr(target, "SCRATCH_BASE", None)
            if limit is not None and end > limit:
                common.die(f"mod ends 0x{end:08x}, past placement limit 0x{limit:08x}")
            blob = bytearray(end - runtime)
            for nm, addr, body in placed:
                blob[addr - runtime:addr - runtime + len(body)] = body
            os.makedirs(os.path.dirname(mod_blob), exist_ok=True)
            open(mod_blob, "wb").write(blob)
            print(f"runtime mod: {len(blob)} bytes @ 0x{runtime:08x} -> {mod_blob}")
        else:
            # Normal (and --full-image) placement: the linked code is spliced at its VMA, so the
            # image itself is complete and needs no loader. CODE_LIMIT (when present) is the end
            # of the code cave; SCRATCH_BASE is only the scratch address, which may sit in a
            # different hole (e.g. the stock-base slot 1).
            if runtime is not None:
                print(f"full-image mod: splicing at 0x{runtime:08x} (no card loader)")
            limit = getattr(target, "CODE_LIMIT", target.SCRATCH_BASE)
            common.splice(img, placed, limit)
        common.audit_k0k1(placed)
        if opts["nohooks"] == "1":
            syms = {}
            print("*** NO-HOOKS MODE: mod spliced but never called -- expect no OSD on the device ***")
        target.install_hooks(img, syms, opts)

    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, "wb").write(img)
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
