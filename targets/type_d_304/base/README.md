# Type D `.304` base: Kodak `.304` (`DV280N.Q1L53.KAZM28.304`, D0926)

The `type-d-304` target is Kodak's factory `.304` firmware. It is **not committed** here.

## Source

Extract from a full 4 MB SPI flash dump of a stock `.304` unit:

```bash
python3 tools/extract_base.py --dump dumps/DUMP_304.BIN --out targets/type_d_304/base/stock-304
```

It writes:

| file | size | SHA256 |
|---|---|---|
| `stock-304.BIN` (packed app block) | 3,996,024 | `fee4446b10648c672d6fbed4ee3f43b96fed925aa7f66ae7318f50629ae4701a` |
| `stock-304.rbn` (unpacked image) | 14,715,948 | `b325b62c8651c389f3436774b61900c0a99ccefcf62687ae763b6610982879d7` |

`tools/osd_build.py` refuses to build if the unpacked SHA256 differs.

## Placement and resolution

`type-d-304` links the mod into the freed second boot-splash slot at `0x80336FD8` (splash-selector
dedupe at `0x108b60`), uses `0x80345000` as cached scratch, and re-encodes the info splash into slot 1.
Resolution is fixed at build time: `--resolution std` (the default) patches the encode-mode table
`0x80DDC598`/`0x80DDC59C` from native 1728x1296 to 1600x1200; `native` leaves it as stocked. The REC
menu offers 16/18/24 fps (default 18) and settings persist in the shifted stock settings struct (NVM
base `0x80E0AC24`). The stock geometry getter runs unchanged at both sizes; the videodoctor 1600 crop
clamp is not applied. See [`../type_d_304_cfg.h`](../../type_d_304_cfg.h) and the target module
[`../../type_d_304.py`](../../type_d_304.py). Build and card-loader emulator tests pass; device
confirmation is pending.
