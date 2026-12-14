# targets/

One module per firmware line. The shared C code and tools live outside this directory; a target supplies:

- the unpacked base image and its SHA256
- the link/entry address, scratch base and `--defsym` addresses
- the constant patch set and hook sites (with the expected original instruction)
- the start-up image slot(s) and how to build/place them
- the output/card mode

| target | family | base | status |
|---|---|---|---|
| `type_d.py` | Type D (`.302`/`.303`/`.304` line) | videodoctor's `FWDV280.BIN` | released reference |
| `type_d_stock.py` | Type D factory `.302` (`KAYG23.302`) | Kodak's stock `FWDV280.BIN` | flashable image, runtime 1600x1200/1728x1296 switch and 16/18/20/24 fps; build 16 device-confirmed (clean preview at both sizes, 20 fps, switching and recordings) |
| `type_e.py` | Type E (`.401`) | stock G3026 `.401` | splash-only full image works; full mod builds for high-RAM runtime placement |

Type D stock placement notes: [`type_d_stock/base/README.md`](type_d_stock/base/README.md). The mod links
into the deduped second boot-splash slot at `0x803370E8`; the combined info splash is re-encoded into
the first slot (`0x80333948`, 14,240 B) and scratch uses the in-image block at `0x80345000` (see
[`type_d_stock_cfg.h`](type_d_stock_cfg.h)). The Dnine cave is not usable for the boot splash. It starts
on the stock native 1728x1296 size; `--resolution std` selects 1600x1200 at boot, and the REC menu switches
between them (applied between recordings). Only the encode table is switched; the stock geometry getter
runs unchanged at both sizes (the vd crop clamp was tried but corrupted the stock 1600 preview).

Type E placement notes: [`type_e/docs/PLACEMENT.md`](type_e/docs/PLACEMENT.md). The `.401` image has no
proven 11 KB code cave; the Type D hole is occupied by `.401` resources, and the large zero runs are asset
pixels or runtime buffers. A Type E mod build therefore links to `0x87100000` and is emitted as a card
loader (`Flashable=no` in the manifest), not as a flashable `FWDV280.BIN`. `--no-mod` keeps the proven
splash-only full-image path.

Naming follows the firmware family, not the serial prefix. A serial can ship with a different firmware
version, so do not use the serial numbers to decide the target.

`build.py --target <name>` selects the module. Keep the Type D output byte-identical (apart from the
manifest's new `Target=` line) when adding a target.

To add a target: copy a module, point it at the base, fill in the addresses/patch table, and add the
base/asset notes under `targets/<name>/`.
