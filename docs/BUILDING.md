# Building

## Requirements

| | |
|---|---|
| OS | Linux or Windows 10/11 with WSL for `build.py`; `build.ps1` is Windows-only |
| Toolchain | `gcc-mipsel-linux-gnu` and `binutils-mipsel-linux-gnu` (tested: Ubuntu 24.04, GCC 12.4) |
| Python 3 | Pillow for the boot splash; numpy for card builds and the type probe; unicorn for `--dump` |
| Base firmware | not bundled. Put videodoctor's base at `base/FWDV280.BIN` ([base/README.md](../base/README.md)) and the factory bases under `targets/<name>/base/` ([targets/README.md](../targets/README.md)). The universal card also uses the patch bases in [pldr/bases.txt](../pldr/bases.txt); missing ones are skipped with a warning |
| `bin/*.exe` | only for `build.ps1` / `--legacy-pack` byte-identical historical rebuilds ([bin/README.md](../bin/README.md)) |

Ubuntu / WSL setup:

```bash
sudo apt install gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu python3-pil python3-numpy
pip install unicorn   # optional: emulator test with --dump
```

## Targets

`build.py --target <name>` selects the firmware line. The default artifact to distribute is the
`universal` card loader; the CLI default remains `type-d` for single-target and legacy commands.

| target | firmware | notes |
|---|---|---|
| `universal` | `type-d` + `type-d-303` + `type-d-304` + `type-e` | **default distribution**. One `FW96658T.BIN` card loader; never flashed |
| `type-d` | videodoctor's `.302` base | released reference |
| `type-d-stock` | Kodak factory `.302` (`KAYG23.302`) | flashable image; device-confirmed |
| `type-d-303` | Kodak factory `.303` (`KAZJ15.303`, A3026) | in-image splash-dedupe placement; emulator-tested, device confirmation pending |
| `type-d-304` | Kodak factory `.304` (`KAZM28.304`, D0926) | in-image splash-dedupe placement; emulator-tested, device confirmation pending |
| `type-e` | stock G3026 `.401` | card-loader build for in-image placement; emulator-tested and device-tested in earlier builds, current build awaits device confirmation |

### Resolution and frame rate

All targets use the same behavior:

- **Resolution is fixed at build time.** `--resolution std` (default) gives 1600×1200 cropped to the
  picture; `--resolution native` gives 1728×1296 with the whole film gate. There is no runtime `Res`
  menu row. `type-d` `native` also drops the 1600 geometry clamp; the factory bases patch only the
  encode-mode table.
- **Frame rate** is 16, 18 or 24 fps, selected in the REC menu and saved across power cycles. The
  default is 18 fps; `--fps-default 16|18|24` overrides it for a build. Normal builds do not offer
  20 fps (a source-level `FPS_20` compile switch remains off by default).
- **Settings persist** on all targets, including Type E: values live in the unit's settings memory.

### Universal card loader (default distribution)

```bash
python3 build.py --target universal --build <N> [--resolution std|native] [--date YYYY-MM-DD]
# optional emulator matrix against a 4 MB flash dump:
python3 build.py --target universal --build <N> --dump <dump.bin>
```

This builds `type-d`, `type-d-303`, `type-d-304` and `type-e` with the same build number and combines
them with `tools/make_pldr.py` into `out/universal/build-<N>/FW96658T.BIN`. It recognises 11 installed
bases by unpacked size and 32-bit word sum: stock `.302`, videodoctor's build, FW 270/271/272/280/292/295,
factory `.303`, factory `.304` and factory `.401`. Each base is patched only against the target with the
same unpacked size; unknown firmware is left untouched. The Type E runtime blob is copied only for
matching Type E bases. `--card` is implied and the per-target artifacts are also staged under their own
`out/` directories.

The card loader never writes SPI flash. Put `FW96658T.BIN` on the card root (remove `FWDV280.BIN`) and
power on. User steps: [USER-GUIDE.md](USER-GUIDE.md#running-in-test-mode-from-the-card-default-distribution).
Bases and emulator details: [pldr/README.md](../pldr/README.md).

### Type D factory `.302` (flashable)

```bash
python3 build.py --target type-d-stock --build <N> [--date YYYY-MM-DD]
```

Builds the mod on Kodak's factory `.302` image. It is flashable and uses a fixed resolution: `std`
(1600×1200) by default, `native` (1728×1296) with `--resolution native`. Base details:
[../targets/type_d_stock/base/README.md](../targets/type_d_stock/base/README.md).

### Type E `.401` (card loader, not flashable)

```bash
python3 build.py --target type-e --build <N> --dump <g3026-dump.bin>
```

`type-e` is emitted as a card loader (`FW96658T.BIN`), never as a flashable `FWDV280.BIN`. Settings
persist in the stock `.401` settings struct. The output directory also contains `vd-osd-hooks.bcl` for
inspection. `--full-image` builds a complete card-loader firmware instead of a runtime patch-loader
(still `Flashable=no`). Placement notes:
[../targets/type_e/docs/PLACEMENT.md](../targets/type_e/docs/PLACEMENT.md).

### Options

`build.py` and `build.ps1` accept the common options; `build.py` is required for `universal` and
accepts `--target <name>`, `--resolution std|native`, `--fps-default 16|18|24`, `--br-default x1|x2|x4`,
`--smr-diag`, `--no-mod`, `--no-splash`, and `--dump <flash.bin>`.

| option | effect |
|---|---|
| `--build N` / `-Build N` | **required**. On-screen `FW N`. Use a new number for every build you flash |
| `--target NAME` | target to build (default `type-d`; use `universal` for the default distribution) |
| `--resolution std\|native` / `-Resolution` | fixed encode size: `std` 1600×1200 (default) or `native` 1728×1296 |
| `--fps-default 16\|18\|24` | compile-time default FPS (default 18) |
| `--br-default x1\|x2\|x4` | compile-time default BR menu value (all targets default `x4`) |
| `--date YYYY-MM-DD` / `-Date` | date on the splash; default today |
| `--card` / `-Card` | also build `FW96658T.BIN` (single-target card loader) |
| `--dump FILE` / `-Dump` | test the card loader in the emulator against a flash dump (needs unicorn) |
| `--no-splash` / `-NoSplash` | keep the target's original start-up image |
| `-Drive E` | Windows: copy the result to the FAT32 card in `E:` |
| `-NoHooks` | diagnostic: constant patches only, no mod code |
| `-Bitrate x1\|x2\|x4` | only with `-NoHooks`: static bitrate |

`--br-default` note: the bitrate lever is a per-frame budget; the *file* bitrate is about 15.5 Mb/s at
18 fps and 20.6 at 24 fps, but write load depends on bytes/frame × capture frames, not the file's FPS
setting. The BR value is sampled at recording start.

### What a build does

For each target, `build.py` unpacks the base if needed, compiles and links `src/osdmenu.c` into the
target's free slot, and runs `tools/osd_build.py`. That verifies the base SHA256, applies constant
patches, places code, runs the `$k0/$k1` safety audit and installs hooks. **Every patch first checks the
original instruction is present**, so a wrong base fails at build time. It then checksums, compresses and
checksums again, stages the output under `out/<target>/build-<N>/` (the default `type-d` uses
`out/build-<N>/`), and writes `manifest.txt` with the hashes. A good run ends with `BUILD OK: FW <N>` and
prints the installed hooks.

Windows PowerShell single-target/legacy build:

```powershell
.\build.ps1 -Build <N>            # -> out\build-<N>\FWDV280.BIN
.\build.ps1 -Build <N> -Card -Drive E
```

### Reproducibility check

A release rebuilds byte-identically from its commit with the same toolchain: check out that commit and
run the command from its [CHANGELOG](CHANGELOG.md) entry. Compare the resulting `manifest.txt` SHA256
with the one listed there. Reference toolchain: `mipsel-linux-gnu-gcc` 12.4.0 and Pillow 12.3.0. A
different Pillow version can change the splash JPEG slightly (the hash changes, nothing else); a
different GCC version may produce different but valid code. Check the hook list and test on a throwaway
reel if you use different tools.

## Flash

```powershell
.\deploy.ps1 -Bin out\build-<N>\FWDV280.BIN -Drive E
```

This requires a FAT32 card. It copies the file, creates the empty `NVTDELFW` folder and flushes the
card. Then safe-eject, insert the card into the powered-off Reels, power on, wait about 30 s (black
screen, LED on; do not cut power), and check the `FW` number. User steps:
[USER-GUIDE.md](USER-GUIDE.md#flashing-permanent-install).

## Run from the card (no flashing)

Build the universal card loader and copy `out/universal/build-<N>/FW96658T.BIN` to the card root:

```bash
python3 build.py --target universal --build <N>
```

At power-on the bootloader runs it from RAM, reads the installed firmware, patches the matching build in
RAM and starts it. Nothing is written to flash; remove the card or the file and the unit boots its
installed firmware. Step-by-step use:
[USER-GUIDE.md](USER-GUIDE.md#running-in-test-mode-from-the-card-default-distribution).

A single-target card loader can still be built for development with `--card` (or `build.ps1 -Card`). A
single-target `.302` card patches the installed `.302` bases and leaves other firmware unpatched; the
universal card covers all 11 patch bases in [pldr/bases.txt](../pldr/bases.txt). Unrecognised firmware
boots unchanged after a brief "Unknown firmware" screen.

- Booting from the card is a little slower than from flash.
- A `FWDV280.BIN` on the same card takes precedence and flashes it; keep it off card-loader cards.
- Settings on all targets, including Type E, are saved in the unit's settings memory as usual.
- Keep only one of `FW96658T.BIN` (mod loader, probe, dumper) on a card.

Details and the emulator test: [pldr/README.md](../pldr/README.md).

### Type probe

```bash
python3 tools/make_probe.py --out out/probe/FW96658T.BIN [--ver <N>] [--dump <flash.bin>]
```

A card program that changes nothing: it shows the installed firmware type, name, code and `Ver:` string,
then starts the firmware normally. It names the firmware, not the hardware. `.302`, `.303` and `.304`
show as `TYPE D`; `.401` shows as `TYPE E`. Unknown firmware shows its code and version. See
[PROBE.md](PROBE.md).

### SD flash dumper

```bash
python3 tools/make_dumper.py --out out/dumper/FW96658T.BIN [--ver <N>] [--dump <flash.bin>]
```

Reads the 4 MB SPI flash to `DUMP.BIN` on the card without writing the flash. It writes FAT32 metadata,
so use a spare card, and **do not post `DUMP.BIN` publicly** (it contains settings and calibration
data). `--no-create` builds the older overwrite-only variant. See [DUMPER.md](DUMPER.md).

### Comparing dumps

```bash
python3 tools/dumpdiff.py old.bin new.bin [--ignore 0x3fd000-0x3fd700] [--unpack]
```

Compares two flash dumps by region (bootloader, packed app, post-app, NVM/config) so normal settings drift
is easy to distinguish from a bad read. `--ignore 0x3fd000-0x3fd700` skips the settings area. `--unpack`
also prints app size and probe/dumper code. Exit status is 0 when the compared ranges are identical, 1
when they differ.

## It didn't flash

If the old `FW` number still boots, check the card:

- **`FWDV280.BIN` is still there** → the bootloader didn't accept it. Usual causes: the card is exFAT or
  NTFS, or larger than 32 GB; the unit wasn't fully off; the file was incomplete after an unsafe eject;
  or the `NVTDELFW` folder is missing or misspelled (the flash then repeats every boot).
- **The file is gone but the old number shows** → the flash ran with a different file than expected.
  Check the build you copied (`manifest.txt` has its hash).

## Recovery

The mod never hooks the boot path, so a bad build still boots far enough to reflash from the card. Flash
a known-good build, or videodoctor's original `FWDV280.BIN`, the normal way. Keep new hooks out of the
boot/motor-init path; see [TECHNICAL.md](TECHNICAL.md#rules-for-new-hooks).

## Debugging on the device

- **The screen is the debugger.** Put what you need to see on the OSD.
- **`-NoHooks` bisect.** If a problem persists with `-NoHooks`, it is in the base firmware; if it goes
  away, it is in our code. Then switch features off one at a time via the `#define` switches at the top
  of `osdmenu.c` (`WB_OVERRIDE`, `OSD_DRAW_WHILE_REC`, `QPFLOOR_CLAMP`, `DIAG_ERASE`).
- UART console at 115200 baud is available on the board for memory dumps and crash output.
