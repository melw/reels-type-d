# targets/

One module per firmware line. The shared C code and tools live outside this directory; a target supplies:

- the unpacked base image and its SHA256
- the link/entry address, scratch base and `--defsym` addresses
- the constant patch set and hook sites (with the expected original instruction)
- the start-up image slot(s) and how to build/place them
- the output/card mode

| target | family | base | status |
|---|---|---|---|
| `type_d.py` | Type D (`.302` line) | videodoctor's `FWDV280.BIN` | released reference |
| `type_d_stock.py` | Type D factory `.302` (`KAYG23.302`) | Kodak's stock `FWDV280.BIN` | flashable image, fixed resolution (std 1600x1200 default), 16/18/24 fps; build 16 device-confirmed (clean previews and recordings at both sizes) |
| `type_d_303.py` | Type D factory `.303` (`KAZJ15.303`, A3026) | `targets/type_d_303/base/stock-303.BIN` | in-image splash-dedupe placement (`0x803370B4`), fixed resolution, persistent settings, 16/18/24 fps; emulator-tested, device confirmation pending |
| `type_d_304.py` | Type D factory `.304` (`KAZM28.304`, D0926) | `targets/type_d_304/base/stock-304.BIN` | in-image splash-dedupe placement (`0x80336FD8`), fixed resolution, persistent settings, 16/18/24 fps; emulator-tested, device confirmation pending |
| `type_e.py` | Type E (`.401`) | stock G3026 `.401` | full mod builds for in-image runtime placement (splash-dedupe slot, cached scratch, SMR ring -2 MiB), emitted as a card loader (`Flashable=no`, x4/18 fps defaults, persistent settings, fixed resolution); emulator-tested, x4/16 validated on 2000+ frames, device confirmation pending |

**Default distribution:** `build.py --target universal` is a pseudo-target that builds `type-d`,
`type-d-303`, `type-d-304` and `type-e` together and emits one combined read-only patch-loader card file
(`out/universal/build-<N>/FW96658T.BIN`). Each base is patched only against the target with the same
unpacked size, and the Type E runtime blob is applied only for matching Type E bases. The CLI `--target`
default remains `type-d` for single-target/development and legacy commands. See
[`../docs/BUILDING.md`](../docs/BUILDING.md) and [`../pldr/README.md`](../pldr/README.md).

Type D stock-base placement notes: [`type_d_stock/base/README.md`](type_d_stock/base/README.md) for
`.302`, and the per-target notes for `.303` ([`type_d_303/base/README.md`](type_d_303/base/README.md))
and `.304` ([`type_d_304/base/README.md`](type_d_304/base/README.md)). All three link the mod into the
deduped second boot-splash slot (`0x803370E8` stock `.302`, `0x803370B4` `.303`, `0x80336FD8` `.304`)
and use the cached in-image block `0x80345000` as scratch (see the targets' cfg headers). The combined
info splash is re-encoded into the first slot; the Dnine cave at `0x8033A888` is not usable for the
boot splash. Resolution is fixed at build time: `--resolution std` (the default) patches the stock
native 1728x1296 encode-mode table to 1600x1200, while `native` leaves it as stocked. The stock geometry
getter runs unchanged at both sizes (the videodoctor crop clamp was tried but corrupted the stock 1600
preview). `type-d` (videodoctor's base) and `type-e` behave the same way: fixed resolution, no `Res`
menu row, 16/18/24 fps with 18 default, settings saved in the unit's settings memory.

Type E placement notes: [`type_e/docs/PLACEMENT.md`](type_e/docs/PLACEMENT.md). The `.401` image has no
free 11 KB zero run, but it stores the boot splash twice: the same 2-byte selector dedupe as `type-d-stock`
frees the 14,240 B slot at `0x80336f20`, where the 13,408 B mod links (832 B spare),
and scratch uses the cached in-image block at `0x80345000` (inside the hidden Dnine notice). Settings use
the stock `.401` settings struct and persist across power cycles. A Type E mod build is still emitted as
a card loader (`Flashable=no` in the manifest), not as a flashable `FWDV280.BIN`: the loader supplies the
blob so the installed firmware stays untouched.

Naming follows the firmware family, not the serial prefix. A serial can ship with a different firmware
version, so do not use the serial numbers to decide the target.

`build.py --target <name>` selects the module. Keep the Type D output byte-identical (apart from the
manifest's new `Target=` line) when adding a target.

To add a target: copy a module, point it at the base, fill in the addresses/patch table, and add the
base/asset notes under `targets/<name>/`.
