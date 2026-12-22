"""Type E target: the `.401` G3026 line.

Uses a complete `.401` address map (see `targets/type_e/docs/ADDRESSES.md`). Like `type-d-stock`,
it links into the second boot-splash slot: `.401` stores the 864x480 splash twice and the only
reference into slot 2 is the splash selector, so pointing that selector at slot 1 frees 14,240 B
(`0x37A0`) ending at the Dnine notice JPEG. Scratch uses the cached in-image block at `0x80345000`
(inside the hidden Dnine calibration notice, which normal boot never decodes).

Settings persist in the stock `.401` settings struct, and the encode size is fixed at build time
(default std 1600x1200). The installed flash image is never modified: the card loader decompresses
it to RAM, applies the hook/dedupe patches and copies the mod blob to its linked in-image address
before handoff, so a mod build runs in test mode and is not a flashable image.
"""
import hashlib
import io
import os

from . import common

NAME = "type-e"
DISPLAY = "Type E"
BASE_RBN = "targets/type_e/base/stock-401.rbn"
BASE_BIN = "targets/type_e/base/stock-401.BIN"
BASE_SHA256 = "09c64ddca6bc226d0705fa11f95380d4a488b58ccca6dedea5ec9b7b50d5ed76"

# In-image placement, as type-d-stock: the second boot-splash slot becomes the code cave and the
# cached in-image block `0x80345000` (inside the hidden Dnine notice) is scratch. The card loader
# still supplies the code at boot, so the installed flash image is never written; only the linked
# addresses changed from the first high-RAM test arena. See docs/PLACEMENT.md.
TEXT_ADDR = 0x80336F20
ENTRY = 0x80336F20
RUNTIME_LOAD = 0x80336F20
SCRATCH_BASE = 0x80345000
SCRATCH_LEN = 0x800
SCRATCH_OFF = SCRATCH_BASE - 0x80000000
# Slot 2 ends where the Dnine notice JPEG starts; the mod must stay below it.
CODE_LIMIT = 0x8033A6C0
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
# Default card mode; mod builds run as a runtime card loader (never flashed).
CARD_MODE = "full-image"
DEFAULT_RES = "std"

# Default BR menu value. Stock `.401` had a 12.365 MiB H.264 bitstream window (576 KiB smaller than
# Type D) that stalled at Frm59 under x4; patch() below trims 2 MiB from the SMR ring to enlarge
# the window to 14.365 MiB (device-validated over 2000+ frames at x4/16). The lever is a per-frame
# budget: the *file* bitrate is bytes/frame x fps, but the card load is bytes/frame x capture-fps
# (the transport is motor-paced), so fps does not change the write load.
DEFAULT_BR = "x4"
# Menu default fps (build.py -> -DFPS_DEFAULT, and the splash tag). Matches the 18 fps default
# across all targets; 16 and 24 remain selectable in the menu. Playback only -- capture is
# motor-paced, so fps does not change the bytes/second the card sees (only BR and resolution do).
FPS_DEFAULT = 18

# The stock `.401` has two adjacent 864x480 start-up JPEG slots (the two D slots are also identical).
SPLASH_OFF = 0x333780
SPLASH_SLOT = 0x37A0
SPLASH_COUNT = 2
# One slot of the stock pair (the two are byte-identical; the pair's combined hash is
# e85af069...a0705b); a mod build checks slot 1 alone because constant_patches has already cleared
# slot 2 for the code cave.
SPLASH_SLOT_SHA256 = "034a474cb71e6d3a6822080626a67e280f595b8fe274ab4d73aa101ce2f6d3e8"
SPLASH_LABEL = "info on Kodak logo"
SPLASH_TAG = True
SPLASH_TAG_FONT = "tools/fonts/CourierPrime-Regular.ttf"


def splash_label(build, date, no_mod):
    if no_mod:
        return "info on Kodak logo (no-mod)"
    return f"info on Kodak logo, FW {build}, {date}"


def _tagged_splash(base_jpg, build, date, res="std", br=DEFAULT_BR, fps=FPS_DEFAULT):
    """Draw the standard feature-summary splash onto the stock Kodak logo and fit SPLASH_SLOT."""
    from PIL import Image, ImageDraw, ImageFont

    im = Image.open(io.BytesIO(base_jpg)).convert("RGB")
    draw = ImageDraw.Draw(im)
    font = ImageFont.truetype(os.path.join(common.ROOT, SPLASH_TAG_FONT), 20)
    res_txt = "1728x1296 (native)" if res == "native" else "1600x1200 (std)"
    vers_no = f"FW {build} " if build else ""
    date_txt = date.replace("-", "/") if date else ""
    lines = [
        f"Res : {res_txt}",
        f"B/R : x1/x2/x4, default {br} ~32Mb/s",
        "WB  : Manual RGB gains, live",
        "Exp : Auto or Manual",
        "Feat: Auto stop at reel end,",
        "      Stall guard, FilmGrain off,",
        f"      3DNR on, FPS 16/18/24 (def {fps}),",
        "      Recording date, OSD stats",
        "      In REC: arrows +/- for menu",
        "", "", "",
        f"Vers: {vers_no}Type E  Date: {date_txt}",
    ]
    y = 152
    for s in lines:
        draw.text((388, y), s, font=font, fill=(120, 0, 0))
        y += 23

    for q in range(95, 9, -1):
        buf = io.BytesIO()
        im.save(buf, "JPEG", quality=q, subsampling=2, optimize=True)
        if buf.tell() <= SPLASH_SLOT:
            return buf.getvalue(), q
    common.die(f"could not fit the splash JPEG into {SPLASH_SLOT} bytes")


# Splash selector at 0x108b80 (a0 != 0 -> slot 2). Point it at slot 1 (the same 2-byte dedupe as
# type-d-stock) so slot 2 can hold the mod. The a0 == 0 site already returns slot 1.
DEDUPE_OFF, DEDUPE_OLD, DEDUPE_NEW = 0x108B80, 0x24426F20, 0x24423780
FREED_OFF, FREED_LEN = 0x336F20, 0x37A0


def constant_patches(img, opts):
    if opts.get("no_mod") == "1":
        print("constant patches: skipped (--no-mod)")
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

    # Free the second boot-splash slot for the mod: point its selector at slot 1 (the only reference
    # into the slot), clear it so the runtime blob has place to land, and zero the cached scratch
    # block inside the hidden Dnine notice. The loader repeats the scratch zeroing at boot.
    common.patch(img, DEDUPE_OFF, DEDUPE_OLD, DEDUPE_NEW, "splash selector (dedupe)")
    img[FREED_OFF:FREED_OFF + FREED_LEN] = bytes(FREED_LEN)
    print(f"splash dedupe: slot 2 -> slot 1, freed {FREED_LEN} B at 0x{0x80000000 + FREED_OFF:08x}")
    for off in (0x125d10, 0x125d30):
        common.patch(img, off, 0x240237a0, 0x240237a0, "splash size getter")   # li v0,0x37a0
    img[SCRATCH_OFF:SCRATCH_OFF + SCRATCH_LEN] = bytes(SCRATCH_LEN)
    print(f"scratch: cleared {SCRATCH_LEN} B at 0x{SCRATCH_BASE:08x} (hidden Dnine notice)")

    # Enlarge the H.264 bitstream window by +2 MiB (12.365 MiB -> 14.365 MiB, exceeding Type D's
    # 12.93 MiB) by trimming 2 MiB off the 41 MiB SMR ring (leaving 39 MiB, still +2 MiB over Type D).
    # Stock .401's 12.365 MiB window is 576 KiB smaller than Type D and triggers a HW bitstream-full
    # interrupt -> stop(30) at Frm59 in x4/16 just before the 60-frame wrap. Both ring-sizing sites
    # do `addiu a0, a0, -1` (a0 = pool_rem/X - 1); changing -1 -> -3 frees 2*X for the bitstream.
    for off in (0x1ac0a4, 0x1ac550):
        common.patch(img, off, 0x2484ffff, 0x2484fffd, "SMR ring -2 MiB (+2 MiB Bs)")
    print("SMR pool: ring -2 MiB (39 MiB), bitstream +2 MiB (14.365 MiB)")


def splash(img, opts):
    if opts.get("splash", "1") == "0":
        print("splash: original stock .401 start-up images")
        return

    # A mod build keeps slot 2 as the code cave; the dedupe patch points its selector at slot 1, so
    # only slot 1 gets the test image. --no-mod writes both slots.
    count = SPLASH_COUNT if opts.get("no_mod") == "1" else 1

    for n in range(count):
        off = SPLASH_OFF + n * SPLASH_SLOT
        cur = bytes(img[off:off + SPLASH_SLOT])
        if hashlib.sha256(cur).hexdigest() != SPLASH_SLOT_SHA256:
            common.die(f"splash @0x{0x80000000 + off:08x} is not the expected stock .401 image -- wrong base?")

    base_jpg = bytes(img[SPLASH_OFF:SPLASH_OFF + SPLASH_SLOT])
    jpg, q = _tagged_splash(base_jpg, opts.get("build", ""), opts.get("date", ""),
                            opts.get("res", "std"),
                            opts.get("br_default") or DEFAULT_BR,
                            opts.get("fps_default") or FPS_DEFAULT)

    for n in range(count):
        common.apply_jpeg_slot(img, SPLASH_OFF + n * SPLASH_SLOT, SPLASH_SLOT, jpg,
                               f"type-e splash slot {n + 1}")
    print(f"splash: info on Kodak logo, {count} slot{'s' if count != 1 else ''} "
          f"({len(jpg)} bytes, JPEG quality {q})")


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
