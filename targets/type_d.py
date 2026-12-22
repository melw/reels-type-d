"""Type D target: videodoctor's base firmware (`.302` line).

Everything in this module is specific to that exact image. The shared build driver is
`tools/osd_build.py`; the shared mechanics are in `targets/common.py`.
"""
import hashlib
import os
import re

from . import common

NAME = "type-d"
DISPLAY = "Type D"
BASE_RBN = "base/vd-FWDV280-D.rbn"
BASE_BIN = "base/FWDV280.BIN"
BASE_SHA256 = "90d2abb68b1232b4c759c774105922888945a9250183c79f1213b37b0bb199c6"

TEXT_ADDR = 0x8034116c
ENTRY = 0x8034116c
SCRATCH_BASE = 0x80345000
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

# The existing layout: build/ and out/build-<N>. New targets get their own namespaces.
BUILD_SUBDIR = ""
STAGE_SUBDIR = ""
CARD_MODE = "patch-loader"
DEFAULT_RES = "std"

SPLASH_OFF, SPLASH_LEN, SPLASH_MAX = 0x333948, 20385, 0x5000
SPLASH_SHA256 = "60cdc9b2ad876beb343d7d2f84e1d2f5ad5f06cd5665945e760c99bc3e4b3af7"
SPLASH_FONT = "tools/fonts/CourierPrime-Regular.ttf"
SPLASH_FONT_SHA256 = "72f793376f8e2841656bf21d77a5de010f2929bd6956a22ee848ad0c7eb978af"


def constant_patches(img, opts):
    # FilmGrain off + 3DNR forced on (these two are what make the picture clean at high bitrate).
    common.patch(img, 0x2f1c60, 0x8c840000, 0x00002021, "FilmGrain")   # lw a0,0(a0) -> move a0,zero
    common.patch(img, 0x2b9d0c, 0x1202001b, 0x1000001b, "3DNR")        # beq s0,v0   -> b (always)
    print("quality: FilmGrain off, 3DNR on")

    # RTC epoch 2000-01-01 -> 1980-01-01.
    common.patch(img, 0x6a2c4, 0x000fa021, 0x000f7821, "RTC epoch")
    print("RTC epoch: 1980-01-01")

    res = opts.get("res", "std")
    if res == "native":
        common.patch(img, 0xddc718, 0x00000640, 0x000006c0, "width")        # 1600 -> 1728
        common.patch(img, 0xddc71c, 0x000004b0, 0x00000510, "height")       # 1200 -> 1296
        common.patch(img, 0x2bfeb0, 0x0c0cebb1, 0x24050030, "geometry")     # drop the 1600 clamp hook
    print(f"resolution: {res}")


def splash(img, opts):
    if opts.get("splash", "1") == "0":
        print("splash: original ('Type D - WIP')")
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
        import io
        from PIL import Image, ImageDraw, ImageFont
    except ImportError:
        common.die("the boot splash needs Pillow: pip install pillow  (or build with --no-splash)")

    old = bytes(img[SPLASH_OFF:SPLASH_OFF + SPLASH_LEN])
    if hashlib.sha256(old).hexdigest() != SPLASH_SHA256:
        common.die(f"splash @0x{0x80000000 + SPLASH_OFF:08x} is not the expected 'Type D - WIP' JPEG -- wrong base?")
    for off in (0x125cf4, 0x125d14):
        common.patch(img, off, 0x24025000, 0x24025000, "splash size getter")    # li v0,0x5000 (assert only)

    pic = Image.open(io.BytesIO(old)).convert("RGB")
    draw = ImageDraw.Draw(pic)
    draw.rectangle([425, 170, 659, 213], fill=(249, 185, 0))             # erase "Type D - WIP"
    font = ImageFont.truetype(io.BytesIO(font_bytes), 20)
    res = opts.get("res", "std")
    res_txt = "1728x1296 (native)" if res == "native" else "1600x1200 (std)"
    fps = opts.get("fps_default") or 18
    lines = [
        "Res : " + res_txt,
        "B/R : x1/x2/x4, default x4 ~32Mb/s",
        "WB  : Manual RGB gains, live",
        "Exp : Auto or Manual",
        "Feat: Auto stop at reel end,",
        "      Stall guard, FilmGrain off,",
        f"      3DNR on, FPS 16/18/24 (def {fps}),",
        "      Recording date, OSD stats",
        "      In REC: arrows +/- for menu",
        "", "", "",                                                      # room for future lines
        f"Vers: FW {build_no} Type D  Date: {build_date.replace('-', '/')}",
    ]
    y = 152                                                              # first line level with the logo top
    for s in lines:
        draw.text((388, y), s, font=font, fill=(130, 95, 0))             # 0dan0's dark ochre text
        y += 23
    jpg = None
    for q in range(95, 20, -1):                                          # best quality that fits the slot
        buf = io.BytesIO()
        pic.save(buf, format="JPEG", quality=q, optimize=True, subsampling=1)
        if buf.tell() <= SPLASH_MAX:
            jpg = buf.getvalue()
            break
    if jpg is None:
        common.die("could not fit the splash JPEG into 20480 bytes")
    img[SPLASH_OFF:SPLASH_OFF + SPLASH_MAX] = bytes(SPLASH_MAX)           # clear the slot, then write
    img[SPLASH_OFF:SPLASH_OFF + len(jpg)] = jpg
    print(f"splash: info, FW {build_no}, {build_date} ({len(jpg)} bytes, JPEG quality {q})")


def install_hooks(img, syms, opts):
    # 1. Per-frame entry: the WB call inside the capture pipeline -> osd_main.
    if "osd_main" in syms:
        common.patch(img, 0x2b7c90, common.jal(0x802b7b7c), common.jal(syms["osd_main"]), "WB call")
        print("hook: WB call -> osd_main")

    # 2. Frame rate: `li a3,0xd2f0; sw a3,0(a1)` -> `jal fps_stub; nop`.
    if "fps_stub" in syms:
        common.patch(img, 0x1f20c8, 0x3407d2f0, common.jal(syms["fps_stub"]), "fps")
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
