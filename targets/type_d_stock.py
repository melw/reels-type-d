"""Type D stock target: Kodak's factory `.302` line (DV280N.Q1L53.KAYG23.302).

This is the stock counterpart of `type_d.py` (videodoctor's base). The two images are the same
firmware family and every mod hook site is byte-identical; the differences are the vd base's
1600x1200 constants, its crop clamp, its 18 fps default, and its injected code/asset changes.

Free space: the stock image stores the 864x480 Kodak boot splash twice, byte for byte, and the
splash selector is the only reference into the second slot. Pointing slot 2 at slot 1 (the same
2-byte change videodoctor used) frees exactly 14,240 B (`0x37A0`) ending at the Dnine notice JPEG.
The 13,392 B mod is linked there.

The info splash is re-encoded into slot 1, so it must fit 14,240 B. That is tight (the stock logo
alone is 14,239 B), but a 4:2:0 encode of the flat Kodak-yellow field keeps the text legible; the
old 4:2:2 encode was the visibly soft one. Slot 2 is the code cave. Scratch cannot live in a splash
slot: the firmware re-decodes slot 1 for the menu and the power-off screen, so clearing it corrupts
those screens. It uses the in-image block at `0x80345000` (the videodoctor base's scratch address,
inside the unused Dnine calibration region) so the mod stays in the cached image area; the build
zeroes the block and `osd_main` clears it once (`SCRATCH_INIT`).

A larger splash would need slot 1 + slot 2 (24,384 B, contiguous) and the mod moved out of slot 2;
the Dnine cave at `0x33A888` is not usable for the boot splash (repointing the boot selector there
black-screens the device even with the stock Dnine JPEG, see `ai-docs/progress-log.md`).

Resolution: the stock `.302` table is native 1728x1296. The REC menu (and a NVM word) switches between
native and std (1600x1200) between recordings; only the encode-mode table entry is switched, and the
stock geometry getter runs unchanged at both sizes. (The vd base's centred crop clamp was ported and
tried on the 1600 path in builds 11-13, but it corrupted the stock 1600 preview; bypassing it in build
15 gave a clean 1600 preview and working recording, so it is not applied.) `--resolution` picks the
initial default.

Status: build 7 booted on a device but had a soft splash and a post-splash init delay; build 8
(Dnine-cave splash, scratch in slot 1) black-screened; build 9 fixed the splash and clean shutdown
but kept the delay with high-RAM scratch; build 10 moved scratch to the cached in-image block and is
device-confirmed fast (instant motor/menu after the splash, clean power-off). Builds 11-15 added the
runtime 1600x1200/1728x1296 switch and 20 fps; build 15 confirmed the 1600 preview is clean once the
tried vd crop clamp is bypassed, and build 16 removes the clamp code (only the encode table switches).
The stock base default remains native 1728x1296.
"""
import hashlib
import io
import os
import re

from . import common

NAME = "type-d-stock"
DISPLAY = "Type D (stock base)"
BASE_RBN = "targets/type_d_stock/base/stock-302.rbn"
BASE_BIN = "targets/type_d_stock/base/stock-302.BIN"
BASE_SHA256 = "63c1dfc1c97d4e80a95905529aa3ea747c22e3c921821bc4fecebf4859b5f461"

# Free space: the second, duplicate boot-splash slot. The dedupe patch below points it at the first
# slot, then this target clears it so `common.splice` can place the mod there.
TEXT_ADDR = 0x803370e8
ENTRY = 0x803370e8
# Scratch uses the videodoctor base's in-image block (`0x80345000`), inside the unused Dnine
# calibration region: cached, so the per-frame scratch reads do not pay the high-RAM penalty that
# build 9 still showed. It cannot be a splash slot (the firmware re-decodes slot 1 at runtime).
SCRATCH_BASE = 0x80345000
SCRATCH_LEN = 0x800
SCRATCH_OFF = SCRATCH_BASE - 0x80000000
# The mod is linked into splash slot 2; the slot ends at the Dnine notice.
CODE_LIMIT = 0x8033A888
CFG_HEADER = "targets/type_d_stock_cfg.h"
DEFSYMS = {
    "orig": 0x802b7b7c,
    "resolve": 0x80006500,
    "set_exp": 0x801df99c,
    "set_gain": 0x801df88c,
    "ae_calc": 0x801e4854,
    "fa_apply": 0x8011eaa0,
    "fa_set_x": 0x801263a8,
    "fa_set_y": 0x8012640c,
}

BUILD_SUBDIR = "type-d-stock"
STAGE_SUBDIR = "type-d-stock"
CARD_MODE = "patch-loader"
DEFAULT_RES = "native"

# Boot splash: slot 1 is the stock Kodak logo (14,239 B JPEG in a 14,240 B slot); slot 2 is an
# identical copy that becomes the code cave. The re-encoded info splash is written back into slot 1,
# and the slot-2 selector is deduped to slot 1 so both size getters keep returning 0x37A0.
SPLASH_OFF, SPLASH_SLOT = 0x333948, 0x37A0
SPLASH_SHA256 = "034a474cb71e6d3a6822080626a67e280f595b8fe274ab4d73aa101ce2f6d3e8"
SPLASH_FONT = "tools/fonts/CourierPrime-Regular.ttf"
SPLASH_FONT_SHA256 = "72f793376f8e2841656bf21d77a5de010f2929bd6956a22ee848ad0c7eb978af"

# Splash selector at 0x108b60 (a0 != 0 -> slot 2). Point it at slot 1 (the videodoctor dedupe) so
# slot 2 can hold the mod. The a0 == 0 site already returns slot 1, so it needs no patch.
DEDUPE_OFF, DEDUPE_OLD, DEDUPE_NEW = 0x108B60, 0x244270E8, 0x24423948

FREED_OFF, FREED_LEN = 0x3370E8, 0x37A0


def constant_patches(img, opts):
    # FilmGrain off + 3DNR forced on: the same stock sites as the videodoctor base.
    common.patch(img, 0x2f1c60, 0x8c840000, 0x00002021, "FilmGrain")   # lw a0,0(a0) -> move a0,zero
    common.patch(img, 0x2b9d0c, 0x1202001b, 0x1000001b, "3DNR")        # beq s0,v0   -> b (always)
    print("quality: FilmGrain off, 3DNR on")

    # RTC epoch 2000-01-01 -> 1980-01-01.
    common.patch(img, 0x6a2c4, 0x000fa021, 0x000f7821, "RTC epoch")
    print("RTC epoch: 1980-01-01")

    res = opts.get("res", "native")
    if res == "std":
        # The runtime resolution hook writes these from the menu/NVM; the build patch makes the very
        # first boot (before osd_main runs) already 1600 wide.
        common.patch(img, 0xddc718, 1728, 1600, "encode width")
        common.patch(img, 0xddc71c, 1296, 1200, "encode height")
        print("resolution: std 1600x1200 (encode table patched; stock geometry getter unchanged)")
    else:
        print("resolution: native 1728x1296 (stock encode table)")

    # Point the second boot-splash choice at the first slot, then clear the now-unreferenced slot so
    # the mod can be linked into it. This is the only reference into the slot (see re-reference §14).
    common.patch(img, DEDUPE_OFF, DEDUPE_OLD, DEDUPE_NEW, "splash selector (dedupe)")
    img[FREED_OFF:FREED_OFF + FREED_LEN] = bytes(FREED_LEN)
    print(f"splash dedupe: slot 2 -> slot 1, freed {FREED_LEN} B at 0x{0x80000000 + FREED_OFF:08x}")

    # Both size getters already return the 14,240 B slot size in the stock image; assert only.
    for off in (0x125cf4, 0x125d14):
        common.patch(img, off, 0x240237a0, 0x240237a0, "splash size getter")    # li v0,0x37a0

    # Zero the in-image scratch block so it is clean even if OnTimer runs before the first osd_main.
    # The stock bytes here are part of the Dnine calibration JPEG, which normal boot never decodes.
    img[SCRATCH_OFF:SCRATCH_OFF + SCRATCH_LEN] = bytes(SCRATCH_LEN)
    print(f"scratch: cleared {SCRATCH_LEN} B at 0x{SCRATCH_BASE:08x} (unused Dnine region)")


def splash(img, opts):
    if opts.get("splash", "1") == "0":
        print("splash: original Kodak start-up image")
        return

    build_no = opts.get("build")
    if not build_no:
        common.die("build number not set")
    build_date = opts.get("date", "")
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", build_date):
        common.die(f"build date must be YYYY-MM-DD, got '{build_date}'")

    font_path = os.path.join(common.ROOT, SPLASH_FONT)
    try:
        font_bytes = open(font_path, "rb").read()
    except OSError:
        common.die(f"splash font missing: {font_path}")
    if hashlib.sha256(font_bytes).hexdigest() != SPLASH_FONT_SHA256:
        common.die("tools/fonts/CourierPrime-Regular.ttf is not the expected file")

    try:
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        common.die("the boot splash needs Pillow: pip install pillow  (or build with --no-splash)")

    old = bytes(img[SPLASH_OFF:SPLASH_OFF + SPLASH_SLOT])
    if hashlib.sha256(old).hexdigest() != SPLASH_SHA256:
        common.die(f"splash @0x{0x80000000 + SPLASH_OFF:08x} is not the expected stock Kodak JPEG "
                   "-- wrong base?")

    pic = Image.open(io.BytesIO(old)).convert("RGB")
    draw = ImageDraw.Draw(pic)
    font = ImageFont.truetype(io.BytesIO(font_bytes), 20)
    lines = [
        "Res : 1728x1296 or 1600x1200",
        "B/R : x1/x2/x4, default x4 ~32Mb/s",
        "WB  : Manual RGB gains, live",
        "Exp : Auto or Manual",
        "Feat: Auto stop at reel end,",
        "      Stall guard, FilmGrain off,",
        "      3DNR on, FPS 16/18/20/24,",
        "      Recording date, OSD stats",
        "      In REC: arrows +/- for menu",
        "", "", "",                                                      # room for future lines
        f"Vers: FW {build_no} Type D  Date: {build_date.replace('-', '/')}",
    ]
    y = 152                                                              # first line level with the logo top
    for s in lines:
        draw.text((388, y), s, font=font, fill=(120, 0, 0))              # dark red on Kodak yellow
        y += 23

    # Slot 1 is only 14,240 B, so pick the best quality that fits. 4:2:0 beats the old 4:2:2 encode
    # on this flat yellow field: it keeps the red text edges cleaner at the same size.
    jpg = None
    for q in range(95, 9, -1):                                           # best quality that fits the slot
        buf = io.BytesIO()
        pic.save(buf, format="JPEG", quality=q, optimize=True, subsampling=2)
        if buf.tell() <= SPLASH_SLOT:
            jpg = buf.getvalue()
            break
    if jpg is None:
        common.die(f"could not fit the splash JPEG into {SPLASH_SLOT} bytes")
    img[SPLASH_OFF:SPLASH_OFF + SPLASH_SLOT] = bytes(SPLASH_SLOT)          # clear slot 1 only
    img[SPLASH_OFF:SPLASH_OFF + len(jpg)] = jpg
    print(f"splash: info on Kodak logo, FW {build_no}, {build_date} "
          f"({len(jpg)} bytes, JPEG quality {q})")


def install_hooks(img, syms, opts):
    # Every site except the fps default is byte-identical between stock `.302` and the vd base
    # (checked 2026-12-12). The stock image ships 20 fps (`0xEA60`); the vd base ships 18.
    # 1. Per-frame entry: the WB call inside the capture pipeline -> osd_main.
    if "osd_main" in syms:
        common.patch(img, 0x2b7c90, common.jal(0x802b7b7c), common.jal(syms["osd_main"]), "WB call")
        print("hook: WB call -> osd_main")

    # 2. Frame rate: `li a3,0xea60; sw a3,0(a1)` -> `jal fps_stub; nop`.
    if "fps_stub" in syms:
        common.patch(img, 0x1f20c8, 0x3407ea60, common.jal(syms["fps_stub"]), "fps")
        img[0x1f20cc:0x1f20d0] = bytes(4)          # old store -> nop (the stub does it)
        print("hook: frame rate -> fps_stub")

    # 3. Bitrate: record-init multiplier.
    if "bitrate_stub" in syms:
        common.patch(img, 0x240588, 0x000318c0, common.j(syms["bitrate_stub"]), "bitrate")
        print("hook: bitrate -> bitrate_stub (menu x1/x2/x4)")
    else:
        br = {"x1": 0x000318c0, "x2": 0x00031900, "x4": 0x00031940}[opts.get("br", "x4")]
        common.patch(img, 0x240588, 0x000318c0, br, "bitrate")
        print(f"bitrate: static 0x{br:08x}")

    # 4. Rate-control minimum Qp.
    if "qpfloor_stub" in syms:
        common.patch(img, 0x241074, 0x2a85000a, common.j(syms["qpfloor_stub"]), "Qp clamp")   # slti a1,s4,10
        common.patch(img, 0x241078, 0x2403000a, 0, "Qp clamp")                                # li v1,10 -> nop
        print("hook: RC Qp clamp -> qpfloor_stub")

    # 5. Movie-window OnTimer entry detour.
    if "my_ontimer" in syms:
        common.patch(img, 0x11e344, 0x27bdff10, common.j(syms["my_ontimer"]), "OnTimer")      # addiu sp,sp,-0xf0
        common.patch(img, 0x11e348, 0xafbe00e8, 0, "OnTimer")                                 # delay slot -> nop
        print("hook: OnTimer -> my_ontimer")

    # 6. UI compose blit.
    if "wrap_compose" in syms:
        common.patch(img, 0x10bc70, common.jal(0x8010c164), common.jal(syms["wrap_compose"]), "compose blit")
        print("hook: compose blit -> wrap_compose")

    # 7. Manual exposure: sensor exposure/gain calls in the two stock AE callbacks.
    if "ae_exp_hook" in syms and "ae_gain_hook" in syms:
        for off in (0x2b6950, 0x2b6c50, 0x2b6f10, 0x2b70d4):
            common.patch(img, off, common.jal(0x801df99c), common.jal(syms["ae_exp_hook"]), "AE set_exp")
        for off in (0x2b697c, 0x2b6c7c, 0x2b6f20, 0x2b70e4):
            common.patch(img, off, common.jal(0x801df88c), common.jal(syms["ae_gain_hook"]), "AE set_gain")
        print("hook: AE set_exp/set_gain (8 sites) -> ae_exp_hook / ae_gain_hook")

    # 8. Manual exposure: per-frame AE calculation.
    if "ae_calc_hook" in syms:
        common.patch(img, 0x2b6bdc, common.jal(0x801e4854), common.jal(syms["ae_calc_hook"]), "AE calc")
        print("hook: AE calc -> ae_calc_hook (frozen in manual)")

    # 9. Kodak zoom bug: frame-adjust apply call.
    if "zoom_apply_hook" in syms:
        common.patch(img, 0x114ddc, common.jal(0x8011eaa0), common.jal(syms["zoom_apply_hook"]), "zoom apply")
        print("hook: zoom apply -> zoom_apply_hook (clamp offsets first)")

    # 10. Button presses: runtime callback pointer, no image patch.
    if "key_cb_hook" in syms:
        print("hook: key callback (runtime) -> key_cb_hook (counts presses)")

    # 11. Resolution geometry: the stock property-48 geometry getter at 0x2bfeac is left untouched.
    # The vd base's crop clamp was tried there (builds 11-13) but corrupts the stock 1600 preview;
    # build 15 (clamp bypassed) had a clean 1600 preview and valid 1600x1200 recording, so only the
    # encode-mode table is switched and the stock geometry path runs at both sizes.
    # 12. GetMovieSizeWidth -> res_width_hook, so NVM_RES is applied before preview setup reads idx0.
    if "res_width_hook" in syms:
        common.patch(img, 0x115710, 0x27bdfff8, common.j(syms["res_width_hook"]), "res width")
        common.patch(img, 0x115714, 0x00041100, 0, "res width delay")
        print("hook: GetMovieSizeWidth -> res_width_hook (sync NVM_RES before preview)")
