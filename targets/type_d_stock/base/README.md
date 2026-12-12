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
  `0x3370E8`), and the selector is the only reference into the second slot. Pointing slot 2 at
  slot 1 frees 14,240 B (`0x37A0`), ending exactly at the Dnine notice JPEG; the mod links there
  at `0x803370E8`;
- there is no free in-image scratch block, so `src/osdmenu.c` is built with
  `targets/type_d_stock_cfg.h`, which moves the scratch state to high RAM (`0x87140000`) and clears it
  once on the first `osd_main` call (high RAM is not zeroed by the firmware's BSS init);
- settings use the real stock NVM words, so they persist across a power-cycle.

`--resolution std` is rejected for now: 1600x1200 needs the videodoctor base's centred crop clamp
ported into this image. Native is the stock size and needs no geometry work.

## Status

The first image builds and packs, and the card patch-loader recognises it (all patch-loader emulator
cases pass). It has not been flashed on a device yet. The first device test should confirm that the
high-RAM scratch block (`0x87140000`) is safe and that the mod starts; the stock code cave itself is
the same deduped splash slot the emulator path exercises.

The A3026 `.303` (`KAZJ15.303`) and D0926 `.304` (`KAZM28.304`) factory images share the same
code/asset layout but are different bases. They would each need their own target module and
SHA256; do not point this target at them.
