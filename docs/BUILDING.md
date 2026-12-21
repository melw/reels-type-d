# Building

## What you need

| | |
|---|---|
| Linux or Windows 10/11 | `build.py` runs natively on Linux (or Windows + WSL) without `.exe` tools; `build.ps1` is Windows-only |
| MIPS cross-toolchain | `gcc-mipsel-linux-gnu` + `binutils-mipsel-linux-gnu` (tested: Ubuntu 24.04 `mipsel-linux-gnu-gcc` 12.4; on newer Ubuntu without `gcc-mipsel-linux-gnu`, an Ubuntu 24.04 `distrobox` works) |
| Python 3 | with Pillow (`python3-pil` / `pip install pillow`) for the boot splash; for `--card` / `-Card` and the type probe also `numpy`; for `--dump` / `-Dump` also `unicorn` |
| target base firmware | not bundled. Each target uses its own base: `type-d` (the CLI default for single-target/legacy builds) uses `base/FWDV280.BIN` (videodoctor's release, [../base/README.md](../base/README.md)); `type-d-stock`, `type-d-303`, `type-d-304` and `type-e` use the factory bases under `targets/<name>/base/` and build without videodoctor's firmware. The **default distribution** target, `universal`, builds `type-d` plus the `.303`, `.304` and `.401` targets, so it needs `base/FWDV280.BIN` and those three factory bases. For the full 11-base universal card it also needs the other `use = patch` files in [../pldr/bases.txt](../pldr/bases.txt): `pldr/bases/stockD.BIN` and `pldr/bases/fw270.BIN`–`fw295.BIN`. Missing patch base files are skipped with a warning, so that firmware simply boots unpatched. See [Targets](#targets) and [../pldr/README.md](../pldr/README.md#the-bases) |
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

`build.py --target <name>` selects the firmware line. The CLI default remains `type-d` for
single-target/development and legacy commands; **the artifact to distribute is the `universal` card
loader** in the first table row and below.

| target | firmware | status |
|---|---|---|
| `universal` | `type-d` + `type-d-303` + `type-d-304` + `type-e` in one card file | **default distribution**; builds all four groups and combines them into one `FW96658T.BIN`; never flashed (see below) |
| `type-d` | videodoctor's `.302` base | released reference; full mod (fixed resolution per build) |
| `type-d-stock` | Kodak's factory `.302` (`KAYG23.302`) | flashable image, runtime 1600×1200/1728×1296 switch and 16/18/20/24 fps; build 16 device-confirmed (clean preview at both sizes, 20 fps, switching and recordings) |
| `type-d-303` | Kodak's factory `.303` (`KAZJ15.303`, A3026) | in-image splash-dedupe placement (`0x803370B4`), runtime 1600×1200/1728×1296 switch and 16/18/20/24 fps; emulator-tested, device confirmation pending |
| `type-d-304` | Kodak's factory `.304` (`KAZM28.304`, D0926) | in-image splash-dedupe placement (`0x80336FD8`), runtime 1600×1200/1728×1296 switch and 16/18/20/24 fps; emulator-tested, device confirmation pending |
| `type-e` | stock G3026 `.401` | full mod builds for in-image runtime placement (splash-dedupe slot, cached scratch) and is emitted as a card loader (x4/18 fps defaults, non-persistent settings, fixed resolution per build); universal FW 320 emulator-tested, in-image x2 and x4/16 (2000+ frames) device-tested, current build awaits device confirmation; see [../targets/type_e/docs/PLACEMENT.md](../targets/type_e/docs/PLACEMENT.md) |

**Resolution.** `--resolution std|native` chooses the encode size: `std` is 1600×1200 cropped to the
picture, `native` is 1728×1296 with the whole film gate. `type-d-stock`, `type-d-303` and `type-d-304`
also switch at runtime: their REC menu has a `Res` row (1728×1296 default), saved in NVM and applied
between recordings. On those targets `--resolution` only selects the initial/build default that
`Reset` restores. `type-d` (videodoctor's base) and `type-e` have no `Res` row; there `--resolution`
fixes the size for the build, and `std` is the default. `type-d-stock`, `type-d-303` and `type-d-304`
default to `native`. `--target universal` gives each included target its own default when
`--resolution` is omitted; passing `--resolution` forwards that value to all four targets (on
`.303`/`.304` it still only sets the initial/`Reset` default, not whether the runtime row exists).

### Universal card loader (default distribution)

The universal card loader is the default way to distribute the mod: one read-only `FW96658T.BIN` that
works on supported installed Type D and Type E firmware without flashing.

```bash
python3 build.py --target universal --build <N>
# optional emulator matrix against a 4 MB flash dump:
python3 build.py --target universal --build <N> --dump <dump.bin>
```

This builds `type-d`, `type-d-303`, `type-d-304` and `type-e` with the same build number, then combines
all four groups with `tools/make_pldr.py`: each base is diffed against the target with its own unpacked
size, their run tables share one pool, and only the Type E rows carry a runtime blob (`base_mod[hit]`).
For the complete 11-base card it needs the four target bases (`base/FWDV280.BIN` for `type-d` plus
the `.303`, `.304` and `.401` target bases) and the other patch bases listed in
[../pldr/bases.txt](../pldr/bases.txt) (`pldr/bases/stockD.BIN` and `fw270`–`fw295`). A missing patch
base file is skipped with a build warning, and that installed firmware then boots unpatched; see
[What you need](#what-you-need) and [../pldr/README.md](../pldr/README.md#the-bases).

The result is `out/universal/build-<N>/FW96658T.BIN` (manifest `Target=universal`,
`Targets=type-d,type-d-303,type-d-304,type-e`). It recognises 11 installed bases by unpacked size and
32-bit word sum: stock `.302`, videodoctor's build, FW 270/271/272/280/292/295, factory `.303`, factory
`.304` and factory `.401`. It patches only the matching target in RAM, copies Type E's blob to `0x80336f20`
and clears `0x80345000` only for Type E bases, and never touches RAM for unknown firmware. `--card` is
implied; the per-target artifacts are staged as usual under their own `out/` directories. `--dump` is
optional and only adds the emulator test; one dump exercises all Type D and Type E cases, the unknown
path, and the other-bootloader path. Distributing the resulting `FW96658T.BIN` and running steps are in
[USER-GUIDE.md](USER-GUIDE.md#running-the-mod-from-the-card-default-distribution).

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
unchanged at both sizes); the `Res` menu choice is saved in NVM and `--resolution std` only changes the
build default (and what `Reset` restores).

Type E mod test (runtime placement, **not flashable**):

```bash
python3 build.py --target type-e --build <N> --card --dump <g3026-dump.bin>
```

A mod build uses the same in-image placement as `type-d-stock`: the 2-byte splash-selector dedupe at
`0x108b80` frees the second boot-splash slot at `0x80336f20`, the 13,200 B mod links there (1,040 B spare before the Dnine
notice), and the cached in-image block `0x80345000` is scratch (settings are not persistent yet). The card loader decompresses the installed `.401` to RAM, applies the
dedupe/hook/SMR-ring patches, copies the blob to `0x80336f20`, zeroes the scratch block, and starts the firmware.
`--card` is implied for a runtime build.
The output directory gets `FW96658T.BIN` plus a `vd-osd-hooks.bcl` hook image for inspection; **no
`FWDV280.BIN` is staged**, because flashing that image would crash the unit. Manifest fields mark this:
`Flashable=no`, `CardMode=runtime`, `ModLoad=`, `ModScratch=`, `ModScratchLen=`, and
`HookImageSHA256=` instead of `FirmwareSHA256=`.

Type E full-image mod (diagnostic, **not flashable**):

```bash
python3 build.py --target type-e --build <N> --full-image --br-default x4
```

`--full-image` splices the mod into the image itself instead of emitting a runtime blob and patch-loader,
so the resulting `FW96658T.BIN` is a complete firmware image that the bootloader decompresses to RAM and
runs without writing flash. Manifest fields are `Flashable=no` and `CardMode=full-image`; no
`vd-osd-hooks.bcl` or `FWDV280.BIN` is staged. This exercises the mod without the runtime-loader path
(used to isolate the `.401` x4 stall).

`--br-default x1|x2|x4` sets the compile-time default of the BR menu item. All targets (`type-d`,
`type-d-stock`, `type-d-303`, `type-d-304`, and `type-e`) now default to `x4`: on `type-e`, stock `.401`
had a 12.365 MiB H.264 bitstream window (`576 KiB` smaller than Type D) that stalled at `Frm 59` under
x4, and `targets/type_e.py` trims 2 MiB from the SMR ring (41→39 MiB) to enlarge the bitstream window to
14.365 MiB (device-validated over a 2000+ frame reel at x4/16). Use the flag to override a target for a
test. The BR value is sampled only at record-init, so changing it mid-recording does not affect the file
already being written. Note that the lever is a per-frame budget: the *file* bitrate is about 15.5 Mb/s
at 18 fps and about 20.6 at 24 fps, but the write load is bytes/frame x capture-fps, so the FPS setting
does not change what the card has to absorb.

The target can also set `FPS_DEFAULT` (all targets default to `18`), which build.py passes to the mod as
`-DFPS_DEFAULT=<n>`; that is the fallback when the scratch slot is empty and the value `RST` restores.
`--fps-default 16|18|20|24` overrides that default for one build (used by the diagnostic build to force
16 fps on Type D). `--smr-diag` replaces the menu page with the 28-row SMR/encoder runtime readout and adds
`Diag=SMR` to the manifest; the x4/16 test build combines `--smr-diag --br-default x4 --fps-default 16`.

## Build

Cross-platform (`build.py`, Linux or Windows+WSL, pure-Python packing via `tools/ntk.py` + `tools/bcl_lz.py`).

**Default distribution: universal card loader** (output `out/universal/build-<N>/FW96658T.BIN`):

```bash
python3 build.py --target universal --build <N> [--dump <flash.bin>] [--date YYYY-MM-DD] [--resolution std|native]
```

Single-target development/legacy builds (`build.py`, output `out/<target>/build-<N>/`):

```bash
python3 build.py --target <name> --build <N> [--card] [--dump <flash.bin>] [--date YYYY-MM-DD] [--resolution std|native]
```

Windows PowerShell (`build.ps1`, using `bin\*.exe`; single-target/legacy only -- use `build.py` for the
universal card loader):

```powershell
.\build.ps1 -Build <N>
```

`<N>` is the number shown on screen as `FW <N>`. Use a new number for every build you flash.

If PowerShell refuses to run scripts:
`powershell -ExecutionPolicy Bypass -File .\build.ps1 -Build <N>`.

What it does (for a single target; `--target universal` runs these steps for each of its four targets
and then merges them into one card file):

0. The first time only for each packed base used, it unpacks it (for example `base\FWDV280.BIN` to
   `base\vd-FWDV280-D.rbn`).
1. Compiles and links `src\osdmenu.c` in WSL at the target's link address, into free space in the base
   (`type-d`: `0x8034116c` in the vd hole; `type-d-stock`: `0x803370E8`, `type-d-303`: `0x803370B4`,
   `type-d-304`: `0x80336FD8`, `type-e`: `0x80336F20`, all in their deduped splash slots).
2. Runs `tools\osd_build.py`. This checks the base's SHA256, applies the constant patches, places the
   code and runs the `$k0/$k1` safety audit. It then installs the hooks. **Every patch first checks the
   original instruction is there**, so a wrong base fails here, not on the device.
3. Checksums, compresses and checksums again → `build\vd-osd.bcl`.
4. Stages the build under `out\<target>\build-<N>\` (the default `type-d` uses `out\build-<N>\`):
   `FWDV280.BIN` for flashable targets, or the non-flashable hook image for Type E runtime builds, plus
   `manifest.txt` (source and firmware hashes).
5. With `-Card` (or `--target universal`, or automatically for Type E runtime builds): builds the card
   `FW96658T.BIN` (`tools\make_pldr.py`, see [Run from the card](#run-from-the-card-no-flashing)).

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
| `-Resolution std|native` | encode size for the default `type-d` target: `std` = 1600×1200 cropped (default), `native` = 1728×1296 whole film gate. `build.py --resolution` accepts the same values for any target; on `type-d-stock`, `type-d-303` and `type-d-304` it only changes the initial default because they also switch at runtime in the `Res` menu row |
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
start-up screen). The resulting `manifest.txt` in the output directory has the SHA256 to compare with the
one listed there.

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

Full user-side steps are in [USER-GUIDE.md](USER-GUIDE.md#flashing-permanent-install).

## Run from the card (no flashing)

The default distribution is the **universal card loader** built above:

```bash
python3 build.py --target universal --build <N>
```

Copy `out/universal/build-<N>/FW96658T.BIN` to the card root. With that file on the card, the bootloader
runs it from RAM at every power-on. It reads the unit's installed firmware, patches it into the matching
target build in RAM and starts it. **Nothing is written to flash.** Remove the card (or the file) and the
unit boots its installed firmware again. Step-by-step use is in
[USER-GUIDE.md](USER-GUIDE.md#running-the-mod-from-the-card-default-distribution).

A single-target Type D patch-loader can still be built for development:

```powershell
.\build.ps1 -Build <N> -Card -Drive E
```

That builds `out\build-<N>\FW96658T.BIN` next to the normal `FWDV280.BIN` and copies it to the card as
`FW96658T.BIN`. A single-target `.302` card patches the installed `.302` bases (stock Type D, videodoctor's
build and the releases since FW 270) and leaves other firmware unpatched. The universal card covers all 11
patch bases in [../pldr/bases.txt](../pldr/bases.txt): `.302` (stock/videodoctor/FW 270–295), factory
`.303` and `.304`, and factory `.401`. Anything not recognised boots unpatched, with "Unknown firmware"
and a code on the start-up screen. This makes the card the quickest way to try a build: no 30 s flash, and
nothing to undo.

- Boot takes slightly longer than from flash, because the firmware is read and unpacked by our code first.
- A `FWDV280.BIN` on the same card takes precedence: that boot flashes it, and from the next boot the card
  file runs on top of the newly flashed firmware. Keep it off any card used for the card loader.
- Type D settings are saved to the unit's settings memory as usual, as with a flashed build. Type E
  `.401` card builds currently keep settings in cleared scratch, so they reset at each power-on.

Details, the base files and the emulator test: [../pldr/README.md](../pldr/README.md).

### Type probe

```bash
python3 tools/make_probe.py --out out/probe/FW96658T.BIN [--ver <N>] [--dump <flash.bin>]
```

The same kind of card file, but it changes nothing: it shows which firmware is installed (`Type probe v<N> / TYPE D / ...`, `Code: SSSSSSSS-ZZZZZZ`, and `Ver: DV280N...` scanned from RAM), then starts the firmware as usual. It names the firmware, not the hardware: a unit flashed with the wrong type shows that wrong type. `.302`, `.303` (A3026) and `.304` (D0926) show as `TYPE D`, and `.401` (G3026) shows as `TYPE E`. Unknown firmware shows `"Unknown firmware"` (or a family-size guess such as `"Unknown (size: Type C)"`), its code, and its `Ver:` string; confirmed code-only firmwares (`0dan0 v7.1 Type C`, `0dan0 v7.7.1 debug Type C`) are also recognised. `--ver <N>` sets the on-screen version, like `--build <N>` sets the firmware's `FW <N>`. It's built from the same source as the patch-loader, see [../pldr/README.md](../pldr/README.md). Using it: [PROBE.md](PROBE.md).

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
