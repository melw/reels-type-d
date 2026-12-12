"""Type E target: the `.401` G3026 line.

The splash-only build reproduces the 2026-12-09 repack that booted on the G3026 in T-mode. The full
mod has a complete `.401` address map (see targets/type_e/docs/ADDRESSES.md) and a config header
that compiles it for a high-RAM runtime arena. There is no proven code cave in the `.401` image, so
a mod build is not a flashable image: the card loader copies the blob to 0x87100000, patches the RAM
hook sites and starts the installed firmware. `--no-mod` keeps the proven full-image splash path.
"""
import hashlib
import os

from . import common

NAME = "type-e"
DISPLAY = "Type E"
BASE_RBN = "targets/type_e/base/stock-401.rbn"
BASE_BIN = "targets/type_e/base/stock-401.BIN"
BASE_SHA256 = "09c64ddca6bc226d0705fa11f95380d4a488b58ccca6dedea5ec9b7b50d5ed76"

# Runtime placement: there is no proven code cave in the `.401` image, so the first mod test runs
# from high RAM. The card loader copies the linked blob to RUNTIME_LOAD, zeroes SCRATCH_BASE and
# starts the installed firmware with the hook sites patched in RAM. See docs/PLACEMENT.md.
TEXT_ADDR = 0x87100000
ENTRY = 0x87100000
RUNTIME_LOAD = 0x87100000
SCRATCH_BASE = 0x87140000
SCRATCH_LEN = 0x800
CFG_HEADER = "targets/type_e_cfg.h"
DEFSYMS = {
    "orig": 0x802b7a84,
    "resolve": 0x80006500,
    "set_exp": 0x801df9b8,
    "set_gain": 0x801df8a8,
    "ae_calc": 0x801e48c0,
    "fa_apply": 0x8011eabc,
    "fa_set_x": 0x801263c4,
    "fa_set_y": 0x80126428,
}

BUILD_SUBDIR = "type-e"
STAGE_SUBDIR = "type-e"
# --no-mod keeps the proven full-image path (the splash-only artifact); a mod build uses
# RUNTIME_LOAD and is emitted as the card loader instead.
CARD_MODE = "full-image"

# The stock `.401` has two adjacent 864x480 start-up JPEG slots (the two D slots are also identical).
# The 2026-12-09 repack replaced both with the same test image; we keep that image as an asset so the
# first type-e build reproduces the shared artifact byte-for-byte.
SPLASH_OFF = 0x333780
SPLASH_SLOT = 0x37A0
SPLASH_COUNT = 2
SPLASH_SHA256 = "e85af069032d913efbfaaa68803b950554be13c08bc068895d3e203ae8a0705b"
SPLASH_ASSET = "targets/type_e/assets/g3026-port-test-864x480.jpg"
SPLASH_LABEL = "G3026 PORT TEST asset (2 slots)"


def constant_patches(img, opts):
    # Keep the known splash-only artifact byte-for-byte: the 2026-12-09 G3026 test changed only
    # the two start-up images and the checksum, so a --no-mod build must apply no code-adjacent
    # patches. The mod build gets the same quality/RTC patches as Type D at their mapped sites.
    if opts.get("no_mod") == "1":
        print("constant patches: skipped (splash-only build)")
        return

    common.patch(img, 0x2f1b68, 0x8c840000, 0x00002021, "FilmGrain")   # lw a0,0(a0) -> move a0,zero
    common.patch(img, 0x2b9c14, 0x1202001b, 0x1000001b, "3DNR")        # beq s0,v0   -> b (always)
    print("quality: FilmGrain off, 3DNR on")

    common.patch(img, 0x6a2c4, 0x000fa021, 0x000f7821, "RTC epoch")
    print("RTC epoch: 1980-01-01")

    # .401 stock encodes 1728x1296 (the Type D "native" size). "std" crops to the Type D default.
    # There is no 1600 clamp to remove on .401: the mapped geometry site already has `li a0,0x30`.
    res = opts.get("res", "std")
    if res == "std":
        common.patch(img, 0xddb8f0, 0x000006c0, 0x00000640, "width")       # 1728 -> 1600
        common.patch(img, 0xddb8f4, 0x00000510, 0x000004b0, "height")      # 1296 -> 1200
    print(f"resolution: {res} (stock .401 is native 1728x1296)")


def splash(img, opts):
    if opts.get("splash", "1") == "0":
        print("splash: original stock .401 start-up images")
        return

    cur = bytes(img[SPLASH_OFF:SPLASH_OFF + SPLASH_SLOT * SPLASH_COUNT])
    if hashlib.sha256(cur).hexdigest() != SPLASH_SHA256:
        common.die(f"splash @0x{0x80000000 + SPLASH_OFF:08x} is not the expected stock .401 images -- wrong base?")

    path = os.path.join(common.ROOT, SPLASH_ASSET)
    try:
        jpg = open(path, "rb").read()
    except OSError:
        common.die(f"splash asset missing: {path}")
    if len(jpg) > SPLASH_SLOT:
        common.die(f"splash asset is {len(jpg)} bytes, slot is {SPLASH_SLOT}")

    for n in range(SPLASH_COUNT):
        common.apply_jpeg_slot(img, SPLASH_OFF + n * SPLASH_SLOT, SPLASH_SLOT, jpg,
                               f"type-e splash slot {n + 1}")
    print(f"splash: G3026 PORT TEST, {SPLASH_COUNT} slots ({len(jpg)} bytes each)")


def install_hooks(img, syms, opts):
    # Mapped .401 hook sites. See targets/type_e/docs/ADDRESSES.md for the alignment evidence.
    # 1. Per-frame entry: WB call -> osd_main.
    if "osd_main" in syms:
        common.patch(img, 0x2b7b98, common.jal(0x802b7a84), common.jal(syms["osd_main"]), "WB call")
        print("hook: WB call -> osd_main")

    # 2. Frame rate: `li a3,0xea60; sw a3,0(a1)` -> `jal fps_stub; nop`.
    if "fps_stub" in syms:
        common.patch(img, 0x1f2134, 0x3407ea60, common.jal(syms["fps_stub"]), "fps")
        img[0x1f2138:0x1f213c] = bytes(4)
        print("hook: frame rate -> fps_stub")

    # 3. Bitrate: record-init multiplier.
    if "bitrate_stub" in syms:
        common.patch(img, 0x2405f4, 0x000318c0, common.j(syms["bitrate_stub"]), "bitrate")
        print("hook: bitrate -> bitrate_stub (menu x1/x2/x4)")
    else:
        br = {"x1": 0x000318c0, "x2": 0x00031900, "x4": 0x00031940}[opts.get("br", "x4")]
        common.patch(img, 0x2405f4, 0x000318c0, br, "bitrate")
        print(f"bitrate: static 0x{br:08x}")

    # 4. Rate-control minimum Qp.
    if "qpfloor_stub" in syms:
        common.patch(img, 0x2410e0, 0x2a85000a, common.j(syms["qpfloor_stub"]), "Qp clamp")
        common.patch(img, 0x2410e4, 0x2403000a, 0, "Qp clamp")
        print("hook: RC Qp clamp -> qpfloor_stub")

    # 5. Movie-window OnTimer entry detour. .401's frame is 0xf8 and its delay slot is `move a3,a2`;
    #    the trampoline reproduces both and resumes at 0x8011e364.
    if "my_ontimer" in syms:
        common.patch(img, 0x11e35c, 0x27bdff08, common.j(syms["my_ontimer"]), "OnTimer")
        common.patch(img, 0x11e360, 0x00c03821, 0, "OnTimer")
        print("hook: OnTimer -> my_ontimer")

    # 6. UI compose blit.
    if "wrap_compose" in syms:
        common.patch(img, 0x10bc90, common.jal(0x8010c184), common.jal(syms["wrap_compose"]), "compose blit")
        print("hook: compose blit -> wrap_compose")

    # 7. Manual exposure: sensor exposure/gain calls in the two stock AE callbacks.
    if "ae_exp_hook" in syms and "ae_gain_hook" in syms:
        for off in (0x2b6868, 0x2b6b60, 0x2b6e18, 0x2b6fdc):
            common.patch(img, off, common.jal(0x801df9b8), common.jal(syms["ae_exp_hook"]), "AE set_exp")
        for off in (0x2b6894, 0x2b6b8c, 0x2b6e28, 0x2b6fec):
            common.patch(img, off, common.jal(0x801df8a8), common.jal(syms["ae_gain_hook"]), "AE set_gain")
        print("hook: AE set_exp/set_gain (8 sites) -> ae_exp_hook / ae_gain_hook")

    # 8. Manual exposure: per-frame AE calculation.
    if "ae_calc_hook" in syms:
        common.patch(img, 0x2b6aec, common.jal(0x801e48c0), common.jal(syms["ae_calc_hook"]), "AE calc")
        print("hook: AE calc -> ae_calc_hook (frozen in manual)")

    # 9. Kodak zoom bug: frame-adjust apply call.
    if "zoom_apply_hook" in syms:
        common.patch(img, 0x114dd0, common.jal(0x8011eabc), common.jal(syms["zoom_apply_hook"]), "zoom apply")
        print("hook: zoom apply -> zoom_apply_hook (clamp offsets first)")

    # 10. Button presses: runtime callback pointer, no image patch.
    if "key_cb_hook" in syms:
        print("hook: key callback (runtime) -> key_cb_hook (counts presses)")
