"""Type D stock target: Kodak's factory `.302` line (DV280N.Q1L53.KAYG23.302).

This is the stock counterpart of `type_d.py` (videodoctor's base). The two images are the same
firmware family and every mod hook site is byte-identical; the differences are the vd base's
1600x1200 constants, its crop clamp, its 18 fps default, and its injected code/asset changes.

Free space: the stock image stores the 864x480 Kodak boot splash twice, byte for byte, and the
splash selector is the only reference into the second slot. Pointing slot 2 at slot 1 (the same
2-byte change videodoctor used) frees exactly 14,240 B (`0x37A0`) ending at the Dnine notice JPEG.
The 13,416 B mod is linked there. Unlike the vd base there is no room for scratch in the image, so
`type_d_stock_cfg.h` moves the scratch state to high RAM (`0x87140000`); `osd_main` clears that block
once at boot because high RAM is not part of the firmware's zeroed BSS.

Resolution: the stock `.302` table is already native 1728x1296. `std` (1600x1200) needs the vd
base's centred crop clamp ported, so this target accepts `native` only for now.

Status: the first image builds, packs and passes the patch-loader emulator tests (the image is a
normal Type D base, so the card loader recognises it). It has not run on a device yet; the first
things to watch are the high-RAM scratch block and whether the mod starts on the real unit.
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

# Free space: the second, duplicate boot-splash slot. The dedupe patch below points it at slot 1,
# then this target clears it so `common.splice` can place the mod there.
TEXT_ADDR = 0x803370e8
ENTRY = 0x803370e8
SCRATCH_BASE = 0x87140000
SCRATCH_LEN = 0x800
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
# identical copy that becomes the code cave. The selector patch is at 0x108b60.
SPLASH_OFF, SPLASH_SLOT = 0x333948, 0x37A0
SPLASH_SHA256 = "034a474cb71e6d3a6822080626a67e280f595b8fe274ab4d73aa101ce2f6d3e8"
SPLASH_FONT = "tools/fonts/CourierPrime-Regular.ttf"
SPLASH_FONT_SHA256 = "72f793376f8e2841656bf21d77a5de010f2929bd6956a22ee848ad0c7eb978af"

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
    if res != "native":
        common.die("type-d-stock builds native 1728x1296 only: --resolution std needs the videodoctor "
                   "1600x1200 crop clamp ported into this base")
    print("resolution: native 1728x1296 (stock encode table, no patch)")

    # Point the second boot-splash choice at the first slot, then clear the now-unreferenced slot so
    # the mod can be linked into it. This is the only reference into the slot (see re-reference §14).
    common.patch(img, DEDUPE_OFF, DEDUPE_OLD, DEDUPE_NEW, "splash selector (dedupe)")
    img[FREED_OFF:FREED_OFF + FREED_LEN] = bytes(FREED_LEN)
    print(f"splash dedupe: slot 2 -> slot 1, freed {FREED_LEN} B at 0x{0x80000000 + FREED_OFF:08x}")

    # Both size getters already return the 14,240 B slot size in the stock image; assert only.
    for off in (0x125cf4, 0x125d14):
        common.patch(img, off, 0x240237a0, 0x240237a0, "splash size getter")    # li v0,0x37a0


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
        "Res : Encode 1728x1296 (native)",
        "B/R : x1/x2/x4, default x4 ~32Mb/s",
        "WB  : Manual RGB gains, live",
        "Exp : Auto or Manual",
        "Feat: Auto stop at reel end,",
        "      Stall guard, FilmGrain off,",
        "      3DNR on, FPS: 16, 18 or 24,",
        "      Recording date, OSD stats",
        "      In REC: arrows +/- for menu",
        "", "", "",                                                      # room for future lines
        f"Vers: FW {build_no} Type D  Date: {build_date.replace('-', '/')}",
    ]
    y = 152                                                              # first line level with the logo top
    for s in lines:
        draw.text((388, y), s, font=font, fill=(120, 0, 0))              # dark red on Kodak yellow
        y += 23

    jpg = None
    for q in range(95, 9, -1):                                           # best quality that fits the slot
        buf = io.BytesIO()
        pic.save(buf, format="JPEG", quality=q, optimize=True, subsampling=1)
        if buf.tell() <= SPLASH_SLOT:
            jpg = buf.getvalue()
            break
    if jpg is None:
        common.die(f"could not fit the splash JPEG into {SPLASH_SLOT} bytes")
    img[SPLASH_OFF:SPLASH_OFF + SPLASH_SLOT] = bytes(SPLASH_SLOT)          # clear slot 1 only
    img[SPLASH_OFF:SPLASH_OFF + len(jpg)] = jpg
    print(f"splash: info on Kodak logo, FW {build_no}, {build_date} ({len(jpg)} bytes, JPEG quality {q})")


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
