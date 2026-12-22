# base/: videodoctor's Type D base (`type-d` target)

This folder holds the base firmware for the **`type-d`** target (videodoctor's custom Type D build).
It is not committed here.

The other targets each use their own base under `targets/<target>/base/`, with their own checksum
and address map. You need this folder when you build `type-d` (the CLI default for single-target/legacy builds) or the
**default distribution**, `--target universal`, which includes `type-d` for the `.302` side of the combined
card loader.

## Which target uses which base

| target | firmware line | base | notes |
|---|---|---|---|
| `type-d` (CLI default) | videodoctor's Type D build (`.302` line) | `base/FWDV280.BIN` unpacked to `base/vd-FWDV280-D.rbn` | this folder; original released reference |
| `type-d-stock` | Kodak factory Type D `.302` (`KAYG23.302`) | `targets/type_d_stock/base/stock-302.*` | see [`../targets/type_d_stock/base/README.md`](../targets/type_d_stock/base/README.md) |
| `type-d-303` | Kodak factory Type D `.303` (`KAZJ15.303`, A3026) | `targets/type_d_303/base/stock-303.*` | see [`../targets/type_d_303/base/README.md`](../targets/type_d_303/base/README.md) |
| `type-d-304` | Kodak factory Type D `.304` (`KAZM28.304`, D0926) | `targets/type_d_304/base/stock-304.*` | see [`../targets/type_d_304/base/README.md`](../targets/type_d_304/base/README.md) |
| `type-e` | stock G3026 Type E `.401` | `targets/type_e/base/stock-401.*` | see [`../targets/type_e/base/README.md`](../targets/type_e/base/README.md) |
| `universal` (**default distribution**) | `type-d` + `type-d-303` + `type-d-304` + `type-e` in one card loader | builds all four targets, so it uses this folder's base **and** the three factory bases above | see [`../docs/BUILDING.md`](../docs/BUILDING.md) and [`../pldr/README.md`](../pldr/README.md) |

Factory bases are made from a full 4 MB SPI flash dump or a known-good packed update with
`tools/extract_base.py`; each target's `base/README.md` has the exact command, size and SHA256.
`type-d-stock` is a separate target and is **not** part of `universal`. A full 11-base universal card
also needs `pldr/bases/stockD.BIN` and `pldr/bases/fw270.BIN`–`fw295.BIN` from the patch base list in
[`../pldr/bases.txt`](../pldr/bases.txt); see [`../pldr/README.md#the-bases`](../pldr/README.md#the-bases).

## Get the `type-d` base

videodoctor posted the packed firmware as `FWDV280.BIN` in the "Hacking the Kodak Reels 8mm Film
Digitizer" thread on tinkerdifferent.com (post 225, January 21, 2026:
https://tinkerdifferent.com/posts/43847/).

Save it here as **`base/FWDV280.BIN`**. On the first `build.py --target type-d` or
`--target universal` build, `build.py` unpacks it with `tools/ntk.py` to
`base/vd-FWDV280-D.rbn`. The legacy Windows `build.ps1` does the same step with
`bin\bfc4ntkVS.exe -d`.

## Check it

| file | size | SHA256 |
|---|---|---|
| `FWDV280.BIN` (as downloaded, packed) | 3,938,896 | `4aba449dba13c5107094b346414c61aad8a73d28a24da827e7e0e46fadf107ec` |
| `vd-FWDV280-D.rbn` (unpacked) | 14,716,332 | `90d2abb68b1232b4c759c774105922888945a9250183c79f1213b37b0bb199c6` |

```bash
sha256sum base/FWDV280.BIN
```

```powershell
Get-FileHash base\FWDV280.BIN -Algorithm SHA256
```

`tools/osd_build.py` refuses to build if the unpacked image's SHA256 differs from the `type-d`
target's `BASE_SHA256`.

## Why this folder's base is pinned

Every address in the `type-d` module (hook sites, RAM variables, `--defsym` functions and the free
space it links into at `0x8034116c`) belongs to this exact image. The patcher also asserts the
original instruction at every patch site, so a wrong base fails at build time instead of producing
firmware that hangs at boot.

Firmware in the same family is now supported through its own target and its own base, not by
pointing another target at a different file:

- **Kodak stock Type D `.302`**: `type-d-stock`
- **Kodak factory Type D `.303` (A3026) and `.304` (D0926)**: `type-d-303` and `type-d-304`
- **stock G3026 Type E `.401`**: `type-e`
- **0dan0's `fw/FWDV280-D.rbn`**: no target in this tree. Its shared memory map is close, but its
  hook layer differs and is known to freeze at boot on Type D, so do not use it as a base for
  `type-d`.

For a firmware with no target yet, add a target module rather than reusing another target's
addresses. `KODAK_ANYBASE=1` skips the SHA256 check while porting and is not a way to run an
unverified base normally; see [`../targets/README.md`](../targets/README.md) and
[`../docs/TECHNICAL.md`](../docs/TECHNICAL.md).

## Which firmware/type do I have?

The target names follow the installed firmware line, not the scanner's serial prefix:

- **Type D**: `.302`, `.303` (A3026) and `.304` (D0926)
- **Type E**: `.401` (G3026)

Use the read-only card [type probe](../docs/PROBE.md) or [SD flash dumper](../docs/DUMPER.md) to see
which firmware is installed before choosing a target or flashing. When in doubt, ask in the forum
thread or check `out/probe/FW96658T.BIN` and `out/dumper/FW96658T.BIN`; do not guess from the serial
number.
