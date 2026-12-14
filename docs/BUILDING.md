# Building

## What you need

| | |
|---|---|
| Linux or Windows 10/11 | `build.py` runs natively on Linux (or Windows + WSL) without `.exe` tools; `build.ps1` is Windows-only |
| MIPS cross-toolchain | `gcc-mipsel-linux-gnu` + `binutils-mipsel-linux-gnu` (tested: Ubuntu 24.04 `mipsel-linux-gnu-gcc` 12.4; on newer Ubuntu without `gcc-mipsel-linux-gnu`, an Ubuntu 24.04 `distrobox` works) |
| Python 3 | with Pillow (`python3-pil` / `pip install pillow`) for the boot splash; for `--card` / `-Card` and the type probe also `numpy`; for `--dump` / `-Dump` also `unicorn` |
| `base/FWDV280.BIN` | videodoctor's Type D release, see [../base/README.md](../base/README.md) |
| stock `.302` app | only for `--target type-d-stock`, see [../targets/type_d_stock/base/README.md](../targets/type_d_stock/base/README.md) |
| `bin/ntkcalcVS.exe`, `bin/bfc4ntkVS.exe` | only needed for `build.ps1` / `--legacy-pack` (byte-identical historical `.BIN` rebuilds), see [../bin/README.md](../bin/README.md) |

Toolchain, once:

```powershell
wsl --install -d Ubuntu              # if you don't have WSL yet
wsl sudo apt update
wsl sudo apt install gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu
pip install pillow
pip install numpy                    # only for -Card and the type probe
pip install unicorn                  # only for the emulator test (-Dump)
```

## Targets

`build.py --target <name>` selects the firmware line. The default is `type-d`, so existing commands are
unchanged.

| target | firmware | status |
|---|---|---|
| `type-d` | videodoctor's `.302`/`.303` base | released reference; full mod |
| `type-d-stock` | Kodak's factory `.302` (`KAYG23.302`) | flashable image, runtime 1600×1200/1728×1296 switch and 16/18/20/24 fps; build 16 device-confirmed (clean preview at both sizes, 20 fps, switching and recordings) |
| `type-e` | stock G3026 `.401` | splash-only full image works; the mod builds for high-RAM runtime placement and is emitted as a card loader (see [../targets/type_e/docs/PLACEMENT.md](../targets/type_e/docs/PLACEMENT.md)) |

Type D on Kodak's stock `.302` base (flashable; no videodoctor dependency):

```bash
python3 build.py --target type-d-stock --build 1 --date 2026-12-12
```

It starts on **native 1728×1296** (the stock encode table), links the mod into the second boot-splash
slot after a 2-byte dedupe, and re-encodes the combined info splash into the first splash slot
(4:2:0, 14,240 B budget) so the runtime re-decode of that slot stays valid. Scratch uses the cached
in-image block at `0x80345000` (the videodoctor base's address, inside the unused Dnine region), which
the build zeroes and `SCRATCH_INIT` clears once; the Dnine cave is not usable for the boot splash (it
black-screens the device). The base is extracted from `pldr/bases/stockD.BIN` or a stock `.302` dump; see
[../targets/type_d_stock/base/README.md](../targets/type_d_stock/base/README.md). The REC menu switches
resolution between recordings (only the encode-mode table is switched; the stock geometry getter is
unchanged at both sizes); `--resolution std` only changes the initial default.

Type E splash-only test image (reproduces the 2026-12-09 G3026 repack byte-for-byte, and is flashable):

```bash
python3 build.py --target type-e --build 1 --no-mod --card
```

That writes `out/type-e/build-1/FWDV280.BIN` and `FW96658T.BIN`. The base is extracted from the G3026 dump
with `tools/extract_base.py`; see [../targets/type_e/base/README.md](../targets/type_e/base/README.md).

Type E mod test (runtime placement, **not flashable**):

```bash
python3 build.py --target type-e --build 2 --card --dump <g3026-dump.bin>
```

`.401` has no proven code cave, so a mod build links to high RAM at `0x87100000`. The card loader copies
the mod blob there, zeroes a scratch block at `0x87140000` (settings are not persistent in this first test),
patches the hook sites in RAM, and starts the installed firmware. `--card` is implied for a runtime build.
The output directory gets `FW96658T.BIN` plus a `vd-osd-hooks.bcl` hook image for inspection; **no
`FWDV280.BIN` is staged**, because flashing that image would crash the unit. Manifest fields mark this:
`Flashable=no`, `CardMode=runtime`, `ModLoad=`, `ModScratch=`, `ModScratchLen=`, and
`HookImageSHA256=` instead of `FirmwareSHA256=`.

## Build

Cross-platform (`build.py`, Linux or Windows+WSL, pure-Python packing via `tools/ntk.py` + `tools/bcl_lz.py`):

```bash
python3 build.py --build <N> [--card] [--dump <flash.bin>] [--date YYYY-MM-DD] [--resolution std|native]
```

Windows PowerShell (`build.ps1`, using `bin\*.exe`):

```powershell
.\build.ps1 -Build <N>
```

`<N>` is the number shown on screen as `FW <N>`. Use a new number for every build you flash.

If PowerShell refuses to run scripts:
`powershell -ExecutionPolicy Bypass -File .\build.ps1 -Build <N>`.

What it does:

0. The first time only, it unpacks `base\FWDV280.BIN` to `base\vd-FWDV280-D.rbn`.
1. Compiles and links `src\osdmenu.c` in WSL at the target's link address, into free space in the base
   (`type-d`: `0x8034116c` in the vd hole; `type-d-stock`: `0x803370E8` in the deduped splash slot).
2. Runs `tools\osd_build.py`. This checks the base's SHA256, applies the constant patches, places the
   code and runs the `$k0/$k1` safety audit. It then installs the hooks. **Every patch first checks the
   original instruction is there**, so a wrong base fails here, not on the device.
3. Checksums, compresses and checksums again → `build\vd-osd.bcl`.
4. Stages `out\build-<N>\FWDV280.BIN` and a `manifest.txt` (source and firmware hashes).
5. With `-Card`: builds the patch-loader `out\build-<N>\FW96658T.BIN` (`tools\make_pldr.py`, see
   [Run from the card](#run-from-the-card-no-flashing)).

A good run ends with `BUILD OK: FW <N>` and lists all the hooks:

```
hook: WB call -> osd_main
hook: frame rate -> fps_stub
hook: bitrate -> bitrate_stub (menu x1/x2/x4)
hook: RC Qp clamp -> qpfloor_stub
hook: OnTimer -> my_ontimer
hook: compose blit -> wrap_compose
hook: AE set_exp/set_gain (8 sites) -> ae_exp_hook / ae_gain_hook
hook: AE calc -> ae_calc_hook (frozen in manual)
hook: zoom apply -> zoom_apply_hook (clamp offsets first)
hook: key callback (runtime) -> key_cb_hook (counts presses)
```

### Options

| option | effect |
|---|---|
| `-Build N` | **required**. The number shown on screen as `FW N`. Use a new number for every build you flash |
| `-Resolution native` | 1728×1296, the whole film gate including sprocket holes. Default for `type-d` is `std` = 1600×1200 cropped to the picture; `type-d-stock` defaults to `native` and rejects `std` for now |
| `-Drive E` | also copy the result to the FAT32 SD card in `E:` (runs `deploy.ps1`) |
| `-NoHooks` | diagnostic: constant patches only, none of the mod's code ever runs. No OSD. |
| `-Bitrate x1\|x2\|x4` | only with `-NoHooks`: static bitrate, because there's no menu |
| `-Date YYYY-MM-DD` | the build date on the boot splash. Default: today. Pass a release's date to rebuild it byte-identically |
| `-Card` | also build `FW96658T.BIN`, the patch-loader: runs from the SD card, never flashes. See [Run from the card](#run-from-the-card-no-flashing) |
| `-Dump file` | with `-Card`: test the patch-loader in an emulator against a flash dump first (needs `pip install unicorn`) |
| `-NoSplash` | keep the target's original start-up image (`type-d`: videodoctor's "Type D - WIP"; `type-d-stock`: the Kodak logo). By default the splash shows a feature summary with `Vers: FW N Type D` and the build date, which tells you which file was flashed even if the mod itself doesn't start. It is drawn with Courier Prime from `tools/fonts/` (SIL Open Font License, see `tools/fonts/OFL.txt`) |

### Reproducibility check

A release rebuilds byte-identically from its commit with the same toolchain: check out that commit and
run the command from its [CHANGELOG](CHANGELOG.md) entry (its build number and the date shown on its
start-up screen). `out\build-<N>\manifest.txt` has the resulting SHA256 to compare with the one listed
there.

Reference toolchain: `mipsel-linux-gnu-gcc` 12.4.0 (Ubuntu 24.04), Pillow 12.3.0. If you get the same
hash, your toolchain matches. The splash JPEG can differ slightly between Pillow versions, which changes
the hash but nothing else. With a different GCC version the code can come out differently and still be
fine, but check the full hook list and test on a throwaway reel.

## Flash

```powershell
.\deploy.ps1 -Bin out\build-<N>\FWDV280.BIN -Drive E
```

This refuses any card that isn't FAT32. It copies the file, creates the empty `NVTDELFW` folder and
flushes Windows' write cache to the card. Then:

1. Safe-eject the card.
2. Insert it into the **powered-off** Reels.
3. Power on. You'll get about 30 s of black screen with the LED on. Don't cut the power.
4. Check the `FW` number on screen.

Full user-side steps are in [USER-GUIDE.md](USER-GUIDE.md#flashing).

## Run from the card (no flashing)

```powershell
.\build.ps1 -Build <N> -Card -Drive E
```

This builds `out\build-<N>\FW96658T.BIN` next to the normal `FWDV280.BIN` and copies it to the card as
`FW96658T.BIN`. With that file on the card, the bootloader runs it from RAM at every power-on. It reads
the unit's installed firmware, patches it into build `<N>` in RAM and starts it. **Nothing is written to
flash.** Remove the card and the unit boots its installed firmware again.

It patches only the installed firmware versions listed in [../pldr/bases.txt](../pldr/bases.txt): stock
Type D, videodoctor's build and the releases since FW 270. Anything else boots unpatched, with "Unknown
firmware" and a code on the start-up screen. This makes it the quickest way to try a test build: no 30 s
flash, and nothing to undo.

- Boot takes slightly longer than from flash, because the firmware is read and unpacked by our code first.
- A `FWDV280.BIN` on the same card takes precedence: that boot flashes it, and from the next boot the card
  file runs on top of the newly flashed firmware.
- Settings are saved to the unit's settings memory as usual, as with a flashed build.

Details, the base files and the emulator test: [../pldr/README.md](../pldr/README.md).

### Type probe

```bash
python3 tools/make_probe.py --out out/probe/FW96658T.BIN [--ver <N>] [--dump <flash.bin>]
```

The same kind of card file, but it changes nothing: it shows which firmware is installed (`Type probe v<N> / TYPE D / ...`, `Code: SSSSSSSS-ZZZZZZ`, and `Ver: DV280N...` scanned from RAM), then starts the firmware as usual. It names the firmware, not the hardware: a unit flashed with the wrong type shows that wrong type. Unknown firmware shows `"Unknown firmware"` (or a family-size guess such as `"Unknown (size: Type C)"`), its code, and its `Ver:` string; confirmed code-only firmwares (`0dan0 v7.1 Type C`, `0dan0 v7.7.1 debug Type C`, reels-type-d FW 295, `A3026 factory`, `D0926 factory`) are also recognised. `--ver <N>` sets the on-screen version, like `--build <N>` sets the firmware's `FW <N>`. It's built from the same source as the patch-loader, see [../pldr/README.md](../pldr/README.md). Using it: [PROBE.md](PROBE.md).

### SD flash dumper

```bash
python3 tools/make_dumper.py --out out/dumper/FW96658T.BIN [--ver <N>] [--dump <flash.bin>]
```

Another card file, but this one makes a 4 MB copy of the SPI flash and saves it as `DUMP.BIN` on the SD card. It never writes the flash chip. Its start-up screen shows the firmware type, code and `Ver:` string (like the probe), so a report can be made from a screenshot. The default build creates `DUMP.BIN` when it is missing or not exactly 4 MiB; `--no-create` builds the older overwrite-only variant. Use a spare FAT32 card: it writes FAT32 metadata. **Do not post `DUMP.BIN` publicly** — it contains settings and calibration data. `--ver <N>` sets the on-screen version. Using it: [DUMPER.md](DUMPER.md).

### Comparing dumps

```bash
python3 tools/dumpdiff.py old.bin new.bin [--ignore 0x3fd000-0x3fd700] [--unpack]
```

The first file is the reference. `dumpdiff.py` splits each difference into loader (`0x0`-`0x4000`), packed app (to the BCL1 end), post-app and the NVM/config block (`0x3F0000`-`0x400000`), so a suspected bad read is easy to tell from normal flash drift. The firmware saves image settings and counters in `0x3FD000`-`0x3FD700`, so two dumps of the same build are not expected to be hash-identical after the menus are used; pass `--ignore 0x3fd000-0x3fd700` to check only the firmware. `--unpack` also decompresses both apps and prints their size and probe/dumper code. Exit status is 0 when the compared ranges are identical, 1 when they differ.

## It didn't flash

The old `FW` number boots. First look at the card:

- **`FWDV280.BIN` is still on the card** → the bootloader didn't accept it. Usual causes:
  - The card is exFAT or NTFS, or larger than 32 GB. The bootloader only reads FAT32.
  - The unit wasn't really off (standby is not off). It needs a cold start.
  - The file was incomplete because the card was pulled without a safe-eject.
  - The `NVTDELFW` folder is missing or misspelled. The flash then runs, but repeats on every boot.
- **The file is gone, but the old FW number shows** → the flash ran with a different file than you
  think. Check which build you copied (`manifest.txt` has its hash).

## Recovery

The mod never hooks the boot path: every hook is in capture, encode or UI code that only runs once
the unit is up. So a bad build still boots far enough to reflash from the card. Flash a known-good
build, or videodoctor's original `FWDV280.BIN`, the normal way.

The risky changes are ones that run **during boot**: a hook at the entry of a function on the
motor-init path, or anything that crashes before the card is read. Keep new hooks out of that path.
See [TECHNICAL.md](TECHNICAL.md#rules-for-new-hooks).

## Debugging on the device

- **The screen is the debugger.** Put what you need to see on the OSD.
- **`-NoHooks` bisect.** Rebuild with -NoHooks. If the problem persists, it's in the
  base firmware; if it goes away, it's in our code. Then switch features off one at a
  time: `#define` switches at the top of `osdmenu.c`
  (`WB_OVERRIDE`, `OSD_DRAW_WHILE_REC`, `QPFLOOR_CLAMP`, `DIAG_ERASE`).
- UART console at 115200 baud is available on the board, for memory dumps and crash output.
