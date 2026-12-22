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

The `.401` image has the same 16,196-byte bootloader and the same duplicated boot-splash layout as
Type D, but it is a real recompile: code and data addresses moved, and the Type D free hole now holds
extra start-up/UI JPEGs and resource data. Every Type E patch must be re-mapped to this image.

The D free hole at file offset `0x34116c` (`0x8034116c`) is occupied here, but the boot splash is
stored twice; the same 2-byte selector dedupe as `type-d-stock` frees a 14,240 B in-image slot at
`0x80336f20`, where a mod build links (13,408 B with the x4 default, 832 B before the Dnine notice).
A mod build is loaded by `FW96658T.BIN` instead of being flashed, with scratch in the cached in-image
block `0x80345000` and persistent settings in the stock `.401` settings struct (`0x80E09F84`). The `.401`
address map and placement notes are in [`../docs/ADDRESSES.md`](../docs/ADDRESSES.md) and
[`../docs/PLACEMENT.md`](../docs/PLACEMENT.md).
