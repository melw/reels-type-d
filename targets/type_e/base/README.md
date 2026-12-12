# Type E base: stock G3026 `.401`

The Type E target is the **`.401` firmware line** first seen on a G3026 (`G3026148BK00315`,
`Ver: DV280N.Q1L54.KAZU26.401`). It is not committed here.

## Source

Use a full 4 MB SPI flash dump of a stock unit (for example `dumps/DUMP_401.BIN`, 2026-12-08), or a
known-good packed `FWDV280.BIN` update for the same build. The extraction script accepts either:

```bash
python3 tools/extract_base.py --dump dumps/DUMP_401.BIN --out targets/type_e/base/stock-401
# or: python3 tools/extract_base.py --bin FWDV280.BIN --out targets/type_e/base/stock-401
```

It writes:

| file | size | SHA256 |
|---|---|---|
| `stock-401.BIN` (packed app block) | 3,995,466 | `7ec822a72a3f8aa56e239632d308000574c91116b91bf4adba733ba05ce9b58f` |
| `stock-401.rbn` (unpacked image) | 14,712,716 | `09c64ddca6bc226d0705fa11f95380d4a488b58ccca6dedea5ec9b7b50d5ed76` |

`tools/osd_build.py` refuses to build if the unpacked SHA256 differs.

## Why this exact file

The `.401` image has the same 16,196-byte bootloader and the same start-up/UI JPEG assets as Type D, but
it is a real recompile: code and data addresses moved. Every Type E patch must be re-mapped to this
image. The D free hole at file offset `0x34116c` (`0x8034116c`) is occupied here, so there is no in-image
code placement. `--no-mod` keeps the proven splash-only full-image path; a mod build links to high RAM
(`0x87100000`) and is loaded by `FW96658T.BIN` instead of being flashed.
