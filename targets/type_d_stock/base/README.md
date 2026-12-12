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
- that 14,240 B slot is too small for the info splash without destroying the logo, so the combined
  splash is written over the hidden Dnine calibration JPEG at `0x33A888` (120,240 B) and both
  selector constants are repointed there. The Dnine picture is factory-only: its only caller is the
  hidden `UIFlowWndCalib` key sequence, so normal boot and the user menus are unaffected;
- both stock splash slots are therefore free: slot 2 holds the mod and slot 1 is the scratch block
  (`0x80333948`). The config header sets `SCRATCH_INIT`, and `osd_main` clears the block once because
  the slot is not part of the firmware's zeroed BSS;
- settings use the real stock NVM words, so they persist across a power-cycle.

`--resolution std` is rejected for now: 1600x1200 needs the videodoctor base's centred crop clamp
ported into this image. Native is the stock size and needs no geometry work.

## Status

Build 7 (first stock-base image) booted on a device. It exposed two problems: the combined splash
was visibly soft because the whole 864x480 picture had been re-encoded at q15 into 14,240 B, and a
motor/initialisation delay appeared after the splash. Build 8 writes a q95 4:2:0 combined splash into
the Dnine cave (the logo crop differs from stock by ~1/255 mean per channel) and moves scratch from
high RAM (`0x87140000`) into freed splash slot 1. Both layouts build, pack and pass all 14
patch-loader emulator cases.

The high-RAM block is the leading delay suspect because the stock `.302` image uses the `0x87xxxxxx`
region, unlike the videodoctor base the earlier builds ran on. Diagnostic card builds for A/B tests
are staged under `out/type-d-stock/`:

| dir | build | what it isolates |
|---|---|---|
| `build-8` | 8 | fixed layout: Dnine splash + slot-1 scratch |
| `diag-nosplash` | 82 | stock splash, new scratch (tests the splash) |
| `diag-nohooks` | 81 | new splash, mod spliced but never called (tests runtime code) |
| `diag-nomod` | 83 | new splash + constant patches, no mod (tests the base image) |

If the delay survives all of them, compare against a pure stock `.302` flash (`STOCK_D.BIN`) before
changing the base further.

The A3026 `.303` (`KAZJ15.303`) and D0926 `.304` (`KAZM28.304`) factory images share the same
code/asset layout but are different bases. They would each need their own target module and
SHA256; do not point this target at them.
