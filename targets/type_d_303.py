"""Type D .303 target: Kodak's factory `.303` line (A3026, DV280N.Q1L53.KAZJ15.303).

Uses the same in-image placement as `type-d-stock`: the second boot-splash slot (`0x803370B4`) is
freed by the splash-selector dedupe and holds the mod; scratch lives at `0x80345000` inside the
unused Dnine calibration region.
"""
import hashlib
import io
import os
import re

from . import common

NAME = "type-d-303"
DISPLAY = "Type D (.303)"
BASE_RBN = "targets/type_d_303/base/stock-303.rbn"
BASE_BIN = "targets/type_d_303/base/stock-303.BIN"
BASE_SHA256 = "c96283c68698c5d33d311694b4e054f112e915804f4aa511d49ea713c899b591"

TEXT_ADDR = 0x803370B4
ENTRY = 0x803370B4
SCRATCH_BASE = 0x80345000
SCRATCH_LEN = 0x800
SCRATCH_OFF = SCRATCH_BASE - 0x80000000
CODE_LIMIT = 0x8033A854
CFG_HEADER = "targets/type_d_303_cfg.h"
DEFSYMS = {
    "orig": 0x802b7b84,
    "resolve": 0x80006500,
    "set_exp": 0x801df9a0,
    "set_gain": 0x801df890,
    "ae_calc": 0x801e4858,
    "fa_apply": 0x8011eaa4,
    "fa_set_x": 0x801263ac,
    "fa_set_y": 0x80126410,
}

BUILD_SUBDIR = "type-d-303"
STAGE_SUBDIR = "type-d-303"
CARD_MODE = "patch-loader"
DEFAULT_RES = "native"

SPLASH_OFF, SPLASH_SLOT = 0x333914, 0x37A0
SPLASH_SHA256 = "034a474cb71e6d3a6822080626a67e280f595b8fe274ab4d73aa101ce2f6d3e8"
SPLASH_FONT = "tools/fonts/CourierPrime-Regular.ttf"
SPLASH_FONT_SHA256 = "72f793376f8e2841656bf21d77a5de010f2929bd6956a22ee848ad0c7eb978af"

DEDUPE_OFF, DEDUPE_OLD, DEDUPE_NEW = 0x108B60, 0x244270B4, 0x24423914
FREED_OFF, FREED_LEN = 0x3370B4, 0x37A0


def constant_patches(img, opts):
    common.patch(img, 0x2f1c68, 0x8c840000, 0x00002021, "FilmGrain")
    common.patch(img, 0x2b9d14, 0x1202001b, 0x1000001b, "3DNR")
    print("quality: FilmGrain off, 3DNR on")

    common.patch(img, 0x6a2c4, 0x000fa021, 0x000f7821, "RTC epoch")
    print("RTC epoch: 1980-01-01")

    res = opts.get("res", "native")
    if res == "std":
        common.patch(img, 0xddc6a8, 1728, 1600, "encode width")
        common.patch(img, 0xddc6ac, 1296, 1200, "encode height")
        print("resolution: std 1600x1200 (encode table patched; stock geometry getter unchanged)")
    else:
        print("resolution: native 1728x1296 (stock encode table)")

    common.patch(img, DEDUPE_OFF, DEDUPE_OLD, DEDUPE_NEW, "splash selector (dedupe)")
    img[FREED_OFF:FREED_OFF + FREED_LEN] = bytes(FREED_LEN)
    print(f"splash dedupe: slot 2 -> slot 1, freed {FREED_LEN} B at 0x{0x80000000 + FREED_OFF:08x}")

    for off in (0x125cf8, 0x125d18):
        common.patch(img, off, 0x240237a0, 0x240237a0, "splash size getter")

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
        "", "", "",
        f"Vers: FW {build_no} Type D  Date: {build_date.replace('-', '/')}",
    ]
    y = 152
    for s in lines:
        draw.text((388, y), s, font=font, fill=(120, 0, 0))
        y += 23

    jpg = None
    for q in range(95, 9, -1):
        buf = io.BytesIO()
        pic.save(buf, format="JPEG", quality=q, optimize=True, subsampling=2)
        if buf.tell() <= SPLASH_SLOT:
            jpg = buf.getvalue()
            break
    if jpg is None:
        common.die(f"could not fit the splash JPEG into {SPLASH_SLOT} bytes")
    img[SPLASH_OFF:SPLASH_OFF + SPLASH_SLOT] = bytes(SPLASH_SLOT)
    img[SPLASH_OFF:SPLASH_OFF + len(jpg)] = jpg
    print(f"splash: info on Kodak logo, FW {build_no}, {build_date} "
          f"({len(jpg)} bytes, JPEG quality {q})")


def install_hooks(img, syms, opts):
    if "osd_main" in syms:
        common.patch(img, 0x2b7c98, common.jal(0x802b7b84), common.jal(syms["osd_main"]), "WB call")
        print("hook: WB call -> osd_main")

    if "fps_stub" in syms:
        common.patch(img, 0x1f20cc, 0x3407ea60, common.jal(syms["fps_stub"]), "fps")
        img[0x1f20d0:0x1f20d4] = bytes(4)
        print("hook: frame rate -> fps_stub")

    if "bitrate_stub" in syms:
        common.patch(img, 0x24058c, 0x000318c0, common.j(syms["bitrate_stub"]), "bitrate")
        print("hook: bitrate -> bitrate_stub (menu x1/x2/x4)")
    else:
        br = {"x1": 0x000318c0, "x2": 0x00031900, "x4": 0x00031940}[opts.get("br", "x4")]
        common.patch(img, 0x24058c, 0x000318c0, br, "bitrate")
        print(f"bitrate: static 0x{br:08x}")

    if "qpfloor_stub" in syms:
        common.patch(img, 0x241078, 0x2a85000a, common.j(syms["qpfloor_stub"]), "Qp clamp")
        common.patch(img, 0x24107c, 0x2403000a, 0, "Qp clamp")
        print("hook: RC Qp clamp -> qpfloor_stub")

    if "my_ontimer" in syms:
        common.patch(img, 0x11e344, 0x27bdff08, common.j(syms["my_ontimer"]), "OnTimer")
        common.patch(img, 0x11e348, 0x00c03821, 0, "OnTimer")
        print("hook: OnTimer -> my_ontimer")

    if "wrap_compose" in syms:
        common.patch(img, 0x10bc70, common.jal(0x8010c164), common.jal(syms["wrap_compose"]), "compose blit")
        print("hook: compose blit -> wrap_compose")

    if "ae_exp_hook" in syms and "ae_gain_hook" in syms:
        for off in (0x2b6958, 0x2b6c58, 0x2b6f18, 0x2b70dc):
            common.patch(img, off, common.jal(0x801df9a0), common.jal(syms["ae_exp_hook"]), "AE set_exp")
        for off in (0x2b6984, 0x2b6c84, 0x2b6f28, 0x2b70ec):
            common.patch(img, off, common.jal(0x801df890), common.jal(syms["ae_gain_hook"]), "AE set_gain")
        print("hook: AE set_exp/set_gain (8 sites) -> ae_exp_hook / ae_gain_hook")

    if "ae_calc_hook" in syms:
        common.patch(img, 0x2b6be4, common.jal(0x801e4858), common.jal(syms["ae_calc_hook"]), "AE calc")
        print("hook: AE calc -> ae_calc_hook (frozen in manual)")

    if "zoom_apply_hook" in syms:
        common.patch(img, 0x114ddc, common.jal(0x8011eaa4), common.jal(syms["zoom_apply_hook"]), "zoom apply")
        print("hook: zoom apply -> zoom_apply_hook (clamp offsets first)")

    if "key_cb_hook" in syms:
        print("hook: key callback (runtime) -> key_cb_hook (counts presses)")

    if "res_width_hook" in syms:
        common.patch(img, 0x115710, 0x27bdfff8, common.j(syms["res_width_hook"]), "res width")
        common.patch(img, 0x115714, 0x00041100, 0, "res width delay")
        print("hook: GetMovieSizeWidth -> res_width_hook (sync NVM_RES before preview)")
