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

Device-confirmed: fast boot, instant motor/menu after the splash, clean power-off, clean previews at
both 1728x1296 and 1600x1200, runtime resolution switching (`Res` menu row), 20 fps, and recordings
at both sizes.

The A3026 `.303` (`KAZJ15.303`) and D0926 `.304` (`KAZM28.304`) factory images share the same
code/asset layout but are different bases with their own shifted address maps. They have their own
targets (`targets/type_d_303.py`, `targets/type_d_304.py`) and base notes under
[`../../type_d_303/base/README.md`](../../type_d_303/base/README.md) and
[`../../type_d_304/base/README.md`](../../type_d_304/base/README.md); do not point this target at them.
