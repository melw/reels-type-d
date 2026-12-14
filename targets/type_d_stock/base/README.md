# Type D stock base: Kodak `.302` (`DV280N.Q1L53.KAYG23.302`)

The `type-d-stock` target is Kodak's own factory Type D firmware, not videodoctor's build. It is
**not committed** here.

## Source

Use any known-good copy of the stock `.302` packed app, for example `pldr/bases/stockD.BIN`
(3,996,144 B, the file the patch-loader and type probe already recognise), or a full 4 MB SPI
flash dump of a stock `.302` unit (the BCL1 app block is at flash offset `0x4000`).

```bash
python3 tools/extract_base.py --bin pldr/bases/stockD.BIN --out targets/type_d_stock/base/stock-302
# or:
python3 tools/extract_base.py --dump <stock-302-dump.bin> --out targets/type_d_stock/base/stock-302
```

It writes:

| file | size | SHA256 |
|---|---|---|
| `stock-302.BIN` (packed app block) | 3,996,144 | `6a08018917aa5bb9798cca1f39c4ecb66171bb96b096e9b62c5be8f55e98259b` |
| `stock-302.rbn` (unpacked image) | 14,716,332 | `63c1dfc1c97d4e80a95905529aa3ea747c22e3c921821bc4fecebf4859b5f461` |

`tools/osd_build.py` refuses to build if the unpacked SHA256 differs.

## Why this base

It is the same firmware family as videodoctor's base, so every mod hook site is byte-identical; the
vd base's differences are its 1600x1200 encode table, its crop clamp, its 18 fps default, and its
injected code/asset changes. On stock `.302`:

- the encode table is already native **1728x1296**;
- the boot-splash selector stores the same 14,239 B Kodak JPEG **twice** (slots at `0x333948` and
  `0x3370E8`). Pointing slot 2 at slot 1 frees 14,240 B (`0x37A0`), ending exactly at the Dnine
  notice JPEG; the mod links there at `0x803370E8`;
- the combined info splash is re-encoded back into slot 1, so it must fit 14,240 B. A 4:2:0 encode of
  the flat yellow field keeps the text legible (the old 4:2:2 encode was the soft one). The firmware
  re-decodes slot 1 for the menu and the power-off screen, so it must stay a valid JPEG at runtime;
- scratch therefore cannot live in either splash slot. It uses the in-image block at `0x80345000`
  (the videodoctor base's scratch address, inside the unused Dnine calibration region), so the mod
  stays in the cached image area; the build zeroes the block and `osd_main` clears it once
  (`SCRATCH_INIT`);
- the hidden Dnine calibration JPEG at `0x33A888` is **not** usable for the boot splash: pointing the
  boot selector there black-screens the device even with the stock Dnine content (2026-12-13);
- settings use the real stock NVM words, so they persist across a power-cycle.

`--resolution std` (1600x1200) is supported: the build patches the encode table for the first boot, and
the runtime hook (`res_width_hook` at `GetMovieSizeWidth`) syncs it from `NVM_RES` before preview setup.
Only the encode-mode table is switched; the stock geometry getter runs unchanged at both sizes. The REC
menu switches at runtime (applied between recordings). The vd base's crop clamp was ported and tried on
the 1600 path (builds 11-13), but it corrupted the stock 1600 preview; build 15 bypassed it and gave a
clean 1600 preview and valid 1600x1200 recordings, so the clamp is not applied.

## Status

Build 7 (first stock-base image) booted on a device. It exposed two problems: the combined splash
was visibly soft because the whole 864x480 picture had been re-encoded at q14 4:2:2 into 14,240 B,
and a motor/initialisation delay appeared after the splash.

Build 8 (q95 4:2:0 splash in the Dnine cave, scratch in freed slot 1) **black-screened on the
device**. Two isolation builds settled it: Dnine + no mod is still black (the Dnine cave/selector
path itself fails), while stock splash + current mod boots (the mod is clean). That stock-splash
build also showed that scratch in slot 1 corrupts the splash the firmware re-decodes for the menu and
power-off (long menu delay, black power-off). The Dnine relocation and slot-1 scratch are both
discarded.

Build 9 returns to the booting build-7 layout: the info splash stays in slot 1 (now 4:2:0 for the
sharper encode), slot 2 holds the mod, and scratch is back at high RAM `0x87140000` with
`SCRATCH_INIT`. All 14 patch-loader emulator cases pass. On the device, build 9 fixed the splash and
the power-off (clean exit), but the main-screen delay remained, so uninitialised scratch was not the
cause.

Build 10 moves scratch to the in-image block at `0x80345000` (the videodoctor base's scratch
address, inside the unused Dnine region). That region is cached, unlike the high-RAM block, so the
per-frame scratch reads no longer stall the live view. The build zeroes the 0x800 block and
`SCRATCH_INIT` clears it again. **Device-confirmed:** build 10 boots fast, the motor and menu react
instantly after the splash, and power-off is clean. The high-RAM `0x87140000` block was the source of
the post-splash delay. This is the current layout.

Build 11 keeps that layout and adds the runtime 1600x1200/1728x1296 switch plus 20 fps. Builds 11-13
tried the vd crop clamp at `0x2bfeac` and all corrupted the 1600 preview. Build 15 bypassed the clamp
(stock geometry getter at both sizes) and device-confirmed a clean 1600 preview and working resolution
switching; the clamp code was removed. Only encode-mode idx0 is switched, and the `Res` menu row writes
it only between recordings.

The A3026 `.303` (`KAZJ15.303`) and D0926 `.304` (`KAZM28.304`) factory images share the same
code/asset layout but are different bases. They would each need their own target module and
SHA256; do not point this target at them.
