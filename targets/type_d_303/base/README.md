# Type D `.303` base: Kodak `.303` (`DV280N.Q1L53.KAZJ15.303`, A3026)

The `type-d-303` target is Kodak's factory `.303` firmware. It is **not committed** here.

## Source

Extract from a full 4 MB SPI flash dump of a stock `.303` unit:

```bash
python3 tools/extract_base.py --dump dumps/DUMP_A3026.BIN --out targets/type_d_303/base/stock-303
```

It writes:

| file | size | SHA256 |
|---|---|---|
| `stock-303.BIN` (packed app block) | 3,996,115 | `ffea307105addea305c20c293f1493082a5f3c1380c559966190b272f2de26d9` |
| `stock-303.rbn` (unpacked image) | 14,716,220 | `c96283c68698c5d33d311694b4e054f112e915804f4aa511d49ea713c899b591` |

`tools/osd_build.py` refuses to build if the unpacked SHA256 differs.

## Placement and resolution

`type-d-303` links the mod into the freed second boot-splash slot at `0x803370B4` (splash-selector
dedupe at `0x108b60`), uses `0x80345000` as cached scratch, and re-encodes the info splash into slot 1.
Resolution is fixed at build time: `--resolution std` (the default) patches the encode-mode table
`0x80DDC6A8`/`0x80DDC6AC` from native 1728x1296 to 1600x1200; `native` leaves it as stocked. The REC
menu offers 16/18/24 fps (default 18) and settings persist in the shifted stock settings struct (NVM
base `0x80E0AD34`). The stock geometry getter runs unchanged at both sizes; the videodoctor 1600 crop
clamp is not applied. See [`../type_d_303_cfg.h`](../../type_d_303_cfg.h) and the target module
[`../../type_d_303.py`](../../type_d_303.py). Build and card-loader emulator tests pass; device
confirmation is pending.
