# Kodak Reels firmware mods (Type D / Type E)

Custom firmware for the **Type D** and **Type E** firmware revisions of the Kodak Reels 8mm / Super 8
film scanner. It adds an on-screen display, a settings menu that survives power cycles, higher-quality
encoding, and guards that stop a recording when the reel ends or the card stalls.

**The default distribution is the universal card loader (test mode build) `FW96658T.BIN`**, built with
`build.py --target universal`. It is one read-only card file that recognises the installed firmware on
Type D (`.302`, `.303`, `.304`) and Type E (`.401`) units, patches the matching build in RAM, and never
writes the SPI flash. The installed firmware stays untouched; remove the card to boot the installed firmware
again. The FW 320 universal build passes the emulator matrix; a device run is still pending. Earlier Type E
in-image runtime builds are device-tested (boot, UI/menu, x2 recordings, and a full 2000+ frame reel at
x4/16 after enlarging the bitstream window). Type E settings are non-persistent scratch for now.

### Universal card loader / test mode (default distribution)

`build.py --target universal` builds `type-d`, `type-d-303`, `type-d-304`, and `type-e`, then combines
them into one `FW96658T.BIN` card loader (about 282 KB). Running from `FW96658T.BIN` is "test mode"
(also called T-mode): at power-on the bootloader loads it into RAM without flashing, reads the
installed firmware from flash (read-only), identifies it by unpacked size and 32-bit word sum, patches
it in RAM into the matching target build, copies Type E's runtime blob only for Type E, and boots
unknown firmware unchanged. Because nothing is ever written to SPI flash, test mode is the primary,
safest way to run the mod. It recognises 11 installed bases: stock `.302`, videodoctor's build, FW
270/271/272/280/292/295, factory `.303` and `.304`, and factory `.401`. See [pldr/README.md](pldr/README.md)
and [docs/BUILDING.md](docs/BUILDING.md#universal-card-loader-default-distribution).

### Firmware lines and naming

- **Type D** (`.302`, `.303`, `.304` — `DV280N.Q1L53.*`): share the same bootloader and app architecture.
  - `.302` (`KAYG23.302`): videodoctor's `type-d` base (`FWDV280.BIN`) and Kodak's factory `type-d-stock` target.
  - `.303` (`KAZJ15.303`, A3026): `type-d-303` target (14,716,220 B, BSS/data shifted `-0x70`, `OnTimer` `sp - 0xf8`).
  - `.304` (`KAZM28.304`, D0926): `type-d-304` target (14,715,948 B, BSS/data shifted `-0x180`, newer `Mar 28 2026` `OS04D10` driver).
- **Type E** (`.401` — `DV280N.Q1L54.KAZU26.401`, G3026): `type-e` target (14,712,716 B, `Q1L54` / `DV280N-04D10` tree, `Mar 28 2026` `OS04D10` driver, BSS shifted `-0xE20`). Because `.401` is a
  `Q1L54` recompile with no free code cave in the Type D location, the Type E mod links into the freed
  second boot-splash slot (`0x80336f20`) with cached scratch at `0x80345000`, and runs through the card
  loader (`FW96658T.BIN`, never flashed).

### Type D stock-base target

The `type-d-stock` target builds the same mod on **Kodak's own factory `.302` image** instead of
videodoctor's base. It needs no forum firmware, starts on the stock native 1728×1296 encode table (the REC
menu also offers 1600×1200, applied between recordings), and is a flashable image. Build 10 is
device-confirmed fast, and build 16 is device-confirmed with the runtime resolution switch and 20 fps;
the 1600×1200 preview, switching and recordings at both sizes are clean without the vd crop clamp.
The `.303` (`type-d-303`) and `.304` (`type-d-304`) factory targets carry the same runtime resolution
switch and 16/18/20/24 fps options; they also run through the universal card loader.

It builds on the work of **videodoctor** (the Type D base firmware: 1600×1200, 18 fps, working auto
exposure) and **0dan0** (the original Type A/B/C mods, the menu approach and the font). This repo
contains only our source, the build scripts and the documentation. **It contains no firmware binaries.**
You supply the chosen base yourself, and the build checks it by SHA256.

> **Not affiliated with Kodak.** Flashing custom firmware is at your own risk. Test on a throwaway reel
> before trusting it with film you can't replace.

## What it does

| |                                                                                                                                                                                      |
|---|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| **Picture** | Bitrate ×4 by default on both Type D and Type E (≈32 Mb/s at ×4, ≈16 at ×2; menu: ×1/×2/×4). FilmGrain off, 3D noise reduction on. 1600×1200 cropped to the image, or native 1728×1296 incl. sprocket holes. Stock-base Type D targets switch between them in the REC menu (saved; applied between recordings); on videodoctor's base and Type E it is a build option |
| **Frame rate** | 16/18/24 fps, menu-selected (default 18); stock-base Type D also offers 20 fps. Written into the file metadata |
| **White balance** | Manual R/G/B gains, live in the preview, saved across power cycles                                                                                                                   |
| **Exposure** | Auto (stock) or manual, saved across power cycles. Fixes the light/dark pumping on dense film                                                                                        |
| **Date** | Sets the recording date written into files (1980–2100), so a reel can carry the year it was shot                                                                                     |
| **OSD** | Frame counter, WB, settings, live Qp / frame size / total size, gain and exposure, build number                                                                                      |
| **Reel end** | Detects when the film runs out, stops the motor and closes the file cleanly (toggle: `ASt`; off in manual exposure)                                                                  |
| **Frame adjust** | Fixes Kodak's own bug: no more corrupted screen when zooming out with the frame near an edge                                                                                         |
| **Stall guard** | If no frame is encoded for ~8 s: `REC STALLED` warning; ~12 s: stops the recording cleanly and saves the file                                                                        |

Running the universal card, flashing, and the menu: **[docs/USER-GUIDE.md](docs/USER-GUIDE.md)**.
Building it: **[docs/BUILDING.md](docs/BUILDING.md)**. Card tools: **[type probe](docs/PROBE.md)** and
**[SD flash dumper](docs/DUMPER.md)**.

## Quick build

Cross-platform (`build.py`, Linux or Windows with WSL) or Windows PowerShell (`build.ps1`):

```bash
# Linux (or WSL Ubuntu 24.04) toolchain + Python packages:
sudo apt install gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu python3-pil python3-numpy

# one-time: the target bases (base/FWDV280.BIN and targets/*/base/) plus the other
# recognised patch bases in pldr/bases.txt; a missing patch base is skipped with a
# warning and is not covered by the card. See base/README.md, targets/*/base/README.md
# and pldr/README.md#the-bases. (Windows build.ps1 also uses bin/*.exe; build.py packs
# natively in Python via tools/ntk.py + bcl_lz.py)

# Recommended distribution: universal card loader, one FW96658T.BIN for
# Type D (.302/.303/.304) + Type E (.401) installed firmware, no flashing
python3 build.py --target universal --build <N>
# optional: run the universal emulator matrix against a flash dump first
python3 build.py --target universal --build <N> --dump <dump.bin>

# Development / single-target builds:
python3 build.py --build <N>                 # -> out/build-<N>/FWDV280.BIN   (<N> = number shown on screen)
python3 build.py --build <N> --card          # also build FW96658T.BIN (single target, runs from the card)

# Type D on Kodak's factory .302 base (flashable; menu 1600x1200/1728x1296, native default)
python3 build.py --target type-d-stock --build <N>

# Type E (.401, G3026) runtime test build (emitted as a card loader, not flashable)
python3 build.py --target type-e --build <N> --card --dump <dump.bin>
```

On Windows PowerShell (with `bin\*.exe` for byte-identical legacy release rebuilds). These are
single-target Type D/legacy commands; the universal card loader is built with `python3 build.py --target
universal` on Linux or Windows+WSL:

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
targets/             one module per firmware line (type-d, type-d-stock, type-d-303, type-d-304, type-e): base hash, addresses, patches, splash
tools/fonts/         Courier Prime for the boot splash (SIL Open Font License)
tools/osd_build.py   target-aware splice/patch engine (each patch asserts the original instruction first)
tools/extract_base.py make a target base from a flash dump or a packed update file
tools/make_pldr.py   builds the patch-loader FW96658T.BIN (used for the universal card loader and single-target card builds; runs a build from the card, no flashing)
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
base/                target base firmware goes here (not committed; type-d's base; factory targets use targets/<name>/base/)
bin/                 the two Novatek packing tools go here (not committed)
docs/                user guide, card tools, building, technical notes, changelog
```

## Documentation

- [USER-GUIDE.md](docs/USER-GUIDE.md): universal card loader, flashing, the menu, what the screen shows, troubleshooting
- [BUILDING.md](docs/BUILDING.md): toolchain, targets, universal card loader, flashing, recovery, card tools, dump comparison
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
