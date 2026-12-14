# Kodak Reels firmware mods (Type D / Type E)

Custom firmware for the **Type D** revision of the Kodak Reels 8mm / Super 8 film scanner. It adds an
on-screen display, a settings menu that survives power cycles, higher-quality encoding, and guards that
stop a recording when the reel ends or the card stalls.

A second firmware line, **Type E** (`.401`, first seen on G3026 units), is in development in the same
repo. The splash-only test image works, and the OSD/menu port now builds. Because `.401` has no safe
code cave, the Type E mod runs from high RAM through the card loader for now; it is not a flashable
image yet. The released feature set and flashing instructions below are Type D until that changes.

The `type-d-stock` target builds the same mod on **Kodak's own factory `.302` image** instead of
videodoctor's base. It needs no forum firmware, starts on the stock native 1728×1296 encode table (the REC
menu also offers 1600×1200, applied between recordings), and is a flashable image. Its first build ran on
a device; build 10 is device-confirmed fast, and build 11 adds the resolution switch and 20 fps. Build 15
confirmed a clean 1600×1200 preview and runtime switching without the vd crop clamp.

It builds on the work of **videodoctor** (the Type D base firmware: 1600×1200, 18 fps, working auto
exposure) and **0dan0** (the original Type A/B/C mods, the menu approach and the font). This repo
contains only our source, the build scripts and the documentation. **It contains no firmware binaries.**
You supply the chosen base yourself, and the build checks it by SHA256.

> **Not affiliated with Kodak.** Flashing custom firmware is at your own risk. Test on a throwaway reel
> before trusting it with film you can't replace.

## What it does

| |                                                                                                                                                                                      |
|---|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| **Picture** | Bitrate ×4 by default (≈32 Mb/s, menu: ×1/×2/×4). FilmGrain off, 3D noise reduction on. 1600×1200 cropped to the image (or native 1728×1296 incl. sprocket holes, as a build option) |
| **Frame rate** | 16/18/24 fps (the stock base also offers 20), menu-selected; written into the file metadata |
| **White balance** | Manual R/G/B gains, live in the preview, saved across power cycles                                                                                                                   |
| **Exposure** | Auto (stock) or manual, saved across power cycles. Fixes the light/dark pumping on dense film                                                                                        |
| **Date** | Sets the recording date written into files (1980–2100), so a reel can carry the year it was shot                                                                                     |
| **OSD** | Frame counter, WB, settings, live Qp / frame size / total size, gain and exposure, build number                                                                                      |
| **Reel end** | Detects when the film runs out, stops the motor and closes the file cleanly (toggle: `ASt`; off in manual exposure)                                                                  |
| **Frame adjust** | Fixes Kodak's own bug: no more corrupted screen when zooming out with the frame near an edge                                                                                         |
| **Stall guard** | If no frame is encoded for ~8 s: `REC STALLED` warning; ~12 s: stops the recording cleanly and saves the file                                                                        |

Using it: **[docs/USER-GUIDE.md](docs/USER-GUIDE.md)**. Building it:
**[docs/BUILDING.md](docs/BUILDING.md)**. Card tools: **[type probe](docs/PROBE.md)** and
**[SD flash dumper](docs/DUMPER.md)**.

## Quick build

Cross-platform (`build.py`, Linux or Windows with WSL) or Windows PowerShell (`build.ps1`):

```bash
# Linux (or WSL Ubuntu 24.04) toolchain + Python packages:
sudo apt install gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu python3-pil python3-numpy

# one-time: base/FWDV280.BIN (videodoctor's release) -- see base/README.md
# (Windows build.ps1 also uses bin/*.exe; build.py packs natively in Python via tools/ntk.py + bcl_lz.py)

python3 build.py --build <N>                 # -> out/build-<N>/FWDV280.BIN   (<N> = number shown on screen)
python3 build.py --build <N> --card          # also build FW96658T.BIN (runs from the card, no flashing)

# Type D on Kodak's factory .302 base (flashable; menu 1600x1200/1728x1296, native default)
python3 build.py --target type-d-stock --build <N>

# Type E (.401, G3026) splash-only test image (flashable full image)
python3 build.py --target type-e --build 1 --no-mod --card

# Type E mod test: runtime/high-RAM placement, emitted as a card loader (not flashable)
python3 build.py --target type-e --build 2 --card --dump <dump.bin>
```

On Windows PowerShell (with `bin\*.exe` for byte-identical legacy release rebuilds):

```powershell
.\build.ps1 -Build <N>              # -> out\build-<N>\FWDV280.BIN
.\build.ps1 -Build <N> -Drive E     # ...and copy it to the FAT32 SD card in E:
.\build.ps1 -Build <N> -Card -Drive E   # or: run it from the card without flashing (pldr\README.md)
```

Each release rebuilds **byte-identically** from its commit. The exact command and the expected SHA256
are in its [CHANGELOG](docs/CHANGELOG.md) entry.

## Repo layout

```
src/osdmenu.c        the whole mod (C + a few small asm stubs)
src/font_data.h      7x12 bitmap font (from 0dan0's project)
targets/             one module per firmware line (type-d, type-d-stock, type-e): base hash, addresses, patches, splash
tools/fonts/         Courier Prime for the boot splash (SIL Open Font License)
tools/osd_build.py   target-aware splice/patch engine (each patch asserts the original instruction first)
tools/extract_base.py make a target base from a flash dump or a packed update file
tools/make_pldr.py   builds the patch-loader FW96658T.BIN (runs a build from the card, no flashing)
tools/make_probe.py  builds the type probe FW96658T.BIN (shows the installed firmware and its type, changes nothing)
tools/make_dumper.py builds the SD flash dumper FW96658T.BIN (saves the whole 4 MB flash to DUMP.BIN on the card)
tools/pldr_common.py shared build steps; splashgen.py + jpegbits.py: the start-up screens
tools/emu_pldr.py    emulator test for the card programs (needs a flash dump, optional)
tools/dumpdiff.py    compare two flash dumps by region (loader / app / post-app / NVM config)
tools/bcl_lz.py      Novatek BCL1/LZ unpacker and packer in Python
tools/ntk.py         Novatek image + BCL1 checksums and packing in Python (no .exe tools needed)
pldr/                the card programs' source (pldr.c for the patch-loader/probe, dumper.c for the dumper) and the firmware the patch-loader/probe recognise (bases.txt)
build.py             cross-platform build (Linux & Windows/WSL): compile -> splice -> Python pack -> stage [--card]
build.ps1            Windows PowerShell build (uses bin/*.exe for legacy byte-identical release rebuilds)
deploy.ps1           copy a build to an SD card (to flash, or -Card to run from the card)
base/                target base firmware goes here (not committed; type-d-stock uses targets/type_d_stock/base/)
bin/                 the two Novatek packing tools go here (not committed)
docs/                user guide, card tools, building, technical notes, changelog
```

## Documentation

- [USER-GUIDE.md](docs/USER-GUIDE.md): flashing, the menu, what the screen shows, troubleshooting
- [BUILDING.md](docs/BUILDING.md): toolchain, first build, flashing, recovery, card tools, dump comparison
- [PROBE.md](docs/PROBE.md): identify the installed firmware from a card, without flashing
- [DUMPER.md](docs/DUMPER.md): save the 4 MB SPI flash to `DUMP.BIN` on the card
- [TECHNICAL.md](docs/TECHNICAL.md): hooks, addresses, memory map, rate control, OSD drawing, how to extend it
- [CHANGELOG.md](docs/CHANGELOG.md)

## Status

The latest release is the top entry in the [CHANGELOG](docs/CHANGELOG.md). Contributions and ports are welcome. Read the hook-safety rules in
TECHNICAL.md first.

## Credits and licence

- **Steve (Mac84)**: the original Kodak Reels hacking, and the first custom firmware, the serial-number lookup tool
- **0dan0**: the Kodak Reels mod project for Types A/B/C, the passive-button menu approach, the font
- **videodoctor**: the Type D base firmware and the original Type D reverse engineering
- Everyone on the tinkerdifferent.com Kodak Reels thread who tested builds and sent freeze reports

MIT licence, see [LICENSE](LICENSE). The base firmware is not part of this repo and is not covered by it.
