# pldr/: programs that run from the SD card (no flashing)

The Type D bootloader has a second card file besides `FWDV280.BIN`: **`FW96658T.BIN`**. When that file is in
the root of the card, the bootloader loads it into RAM and runs it. **It never writes it to flash.** Remove
the card (or the file) and the unit boots its installed firmware again. Field reports show that Type C units
and the newer A3026 units run it too.

Three programs run from that slot, all using the name `FW96658T.BIN` (so only one can be on a card):

- **the patch-loader** (`build.py --card` for one target; **`build.py --target universal` is the default
  distribution**, one card covering Type D `.302`/`.303`/`.304` and Type E `.401`): runs a build on top of
  the installed firmware, without flashing.
- **the type probe** (`python3 tools/make_probe.py`): shows which firmware is installed and which type it is
  for, and changes nothing. It names the firmware, not the hardware: a unit flashed with the wrong type shows
  that wrong type.
- **the SD flash dumper** (`python3 tools/make_dumper.py`): reads the whole 4 MB SPI flash and writes it to
  `DUMP.BIN` on the card. It never writes the flash chip, but it does write the card's FAT32 metadata. The
  dump contains settings and calibration data, so don't post it publicly.

The patch-loader and the probe are built from `pldr.c`; the dumper from `dumper.c` (same `entry.S`).
User-facing guides: running the mod from the card [USER-GUIDE](../docs/USER-GUIDE.md#running-the-mod-from-the-card-default-distribution),
[type probe](../docs/PROBE.md) and [SD flash dumper](../docs/DUMPER.md).

## What the patch-loader and probe do at every power-on

1. **Check the bootloader** (read only). Are the bootloader routines they need exactly the Type D ones? The
   check covers 38 words from [sig.h](sig.h): the start of every routine used, plus the bootloader's id string.
2. **Read and unpack the installed firmware** from flash:
   - Type D bootloader: with its own read and decompress routines.
   - Any other bootloader: with their own SPI flash read (only the READ command `0x03`) and their own
     unpacker. The result must then pass the bootloader's image checksum, or they stop.
3. **Recognise it** by its unpacked size and a 32-bit word sum, as one of the firmware versions in
   [bases.txt](bases.txt):
   - patch-loader, known base: patch the RAM copy into the target build it was made from (the `-Build`
     number). The installed flash image is not modified. If that target needs a separate runtime mod blob
     (Type E, where the code lives in a freed splash slot), copy the blob to its linked address and clear
     its scratch block first. Type D's mod is already part of the patched target words.
   - type probe, known firmware: put a `"Type probe v<N> / TYPE X / <firmware name>"` screen in place of its
     start-up picture (`.302`/`.303`/`.304` show as `TYPE D`, `.401` as `TYPE E`; also recognises confirmed
     code-only firmwares `0dan0 v7.1 Type C` and `0dan0 v7.7.1 debug Type C`).
   - patch-loader and probe, unknown firmware: put `"Unknown firmware"` (or in the probe, a family-size
     guess such as `"Unknown (size: Type C)"` when the unpacked size matches a known family) in place of its
     start-up picture, and **don't patch it**. If no start-up picture can be found, pause for about 15 s instead.
4. **Start it** exactly like a normal boot from flash.

Every screen also shows a **code**, `SSSSSSSS-ZZZZZZ`: the word sum, then the low 24 bits of the size, in hex.
The type probe and the dumper also scan unpacked RAM for the factory `DV280N.*` build string and
show **`Ver: ...`** under the code. For an unknown firmware, the code and `Ver:` string are what to report.
The dumper does the same recognition for its status screen, then writes `DUMP.BIN`. The screen is assembled at
boot from precomputed JPEG pieces (`tools/splashgen.py`, `tools/jpegbits.py`). It's written only where the old
picture was, and only if it fits.

Unknown firmware is never patched, and the runtime mod blob/scratch are only touched when the installed
firmware's size and word sum match a known base that asks for one (`base_mod[hit] >= 0`). The mod calls
into the firmware at fixed addresses, so it must never be applied to a firmware whose layout we haven't
checked. Any firmware with no target module in this tree is treated as unknown: it shows `"Unknown firmware"`
briefly and then starts unchanged.

The patch-loader contains only our code and the target build's words at the places that differ, no complete
Kodak firmware. A single-target Type D `.302` build is about 175 KB, `.303`/`.304` about 54 KB, Type E about
67 KB, and the combined universal (`type-d` + `type-d-303` + `type-d-304` + `type-e`) is about 282 KB. The
probe is about 261 KB and the dumper about 196 KB.

## Building

```bash
# Recommended distribution: one card loader for Type D (.302/.303/.304) + Type E (.401)
python3 build.py --target universal --build <N>
python3 build.py --target universal --build <N> --dump <file>
                                                      # ...also run the emulator matrix
                                                      # -> out/universal/build-<N>/FW96658T.BIN

# Development single-target patch-loader -> out/build-<N>/FW96658T.BIN
python3 build.py --build <N> --card
python3 build.py --build <N> --card --dump <file>    # ...and test it in an emulator first (see below)

python3 tools/make_probe.py --out out/probe/FW96658T.BIN [--ver <N>] [--dump <file>]  # type probe
python3 tools/make_dumper.py --out out/dumper/FW96658T.BIN [--ver <N>] [--dump <file>] # SD flash dumper
```

**Default distribution:** use the universal card loader. It combines every patch target into one
`FW96658T.BIN` that covers all 11 `use = patch` bases; single-target card builds are for development and
diagnostics. To cover all 11 bases the build needs their files in `pldr/bases.txt`; missing ones are
skipped with a warning (units with that firmware boot unpatched). `--target universal`
builds `type-d`, `type-d-303`, `type-d-304` and `type-e` with the same `--build`, date and option
overrides, then passes all four groups to `tools/make_pldr.py` with repeated
`--target-rbn`/`--target-bin`/`--target-mod` arguments. Each base is diffed against the target with its own
unpacked size (`.302` bases against `type-d`, `.303` against `type-d-303`, `.304` against `type-d-304`,
`.401` against `type-e`), their runs share one `pool[]`, and the Type E runtime blob is selected by
`base_mod[hit]`. The manifest records `Target=universal`,
`Targets=type-d,type-d-303,type-d-304,type-e`, and the combined `CardBases=` list.
`--dump` is optional and only adds the emulator test. Calling `make_pldr.py` directly with repeated
groups works the same way (see its docstring); a single `--target-rbn` still builds a single-target card.

`--ver <N>` sets the tool version shown in the screen heading (each tool defaults to its current version),
like `build.py --build <N>` sets the firmware's on-screen `FW <N>`. `--no-create` builds the overwrite-only
dumper.

*(On Windows PowerShell you can also use `.\build.ps1 -Build <N> -Card [-Drive E] [-Dump <file>]`.)*

These build tools need Python with Pillow and numpy (`pip install pillow numpy`) for the screens.

- `tools/pldr_common.py`: the shared steps. It loads and verifies the bases, picks the highest JPEG quality
  at which every screen fits its picture, compiles natively on Linux (or via WSL on Windows), runs the `.bss`
  and `$k0/$k1` audits, and writes the raw image (header, size word, bootloader checksum).
- `tools/make_pldr.py`: the patch-loader. It finds the words in which each base differs from its target,
  stores each target word once in a shared pool, writes `build\pldr\bases.h` and `mod.h`, and compiles
  with `-DPATCH`. With multiple target groups it diffs each group separately and merges their run tables
  and mod pool into the same image.
- `tools/make_probe.py`: the probe. It writes one screen per known firmware, plus the unknown one, into
  `build\probe\`. Its device-test options are `--exclude NAME` (treat a known firmware as unknown) and
  `--badsig` (act as if the bootloader weren't Type D).
- `tools/make_dumper.py`: the SD flash dumper. It writes the status/type screens into `build\dumper\`,
  compiles `dumper.c` (with `-DDUMPER_CREATE` for the default create build) and runs the emulator's
  create-case tests. `--no-create` builds the overwrite-only variant.

## The bases

[bases.txt](bases.txt) lists the firmwares the patch-loader and probe recognise. Each line has its type, the file
offset of its start-up picture, its use, and the SHA256 of the packed file. Use `patch` means the patch-loader
patches it and the probe shows it. Use `probe` means only the probe shows it. The dumper has its own type table
in `tools/make_dumper.py`, keyed only by unpacked size and word sum. The files themselves aren't committed. Put
them where `bases.txt` says:

| name | file | where to get it |
|---|---|---|
| `stockD` | `pldr\bases\stockD.BIN` | Kodak's stock Type D `FWDV280.BIN` |
| `vdD` | `base\FWDV280.BIN` | videodoctor's build: the build base, see [../base/README.md](../base/README.md) |
| `fw270`, `fw280`, `fw292`, `fw295` | `pldr\bases\fw<N>.BIN` | the release posts in the forum thread, or rebuild from the release commit with the command in [CHANGELOG.md](../docs/CHANGELOG.md) |
| `fw271`, `fw272` | `pldr\bases\fw<N>.BIN` | the release posts in the forum thread |
| `stock303` | `targets/type_d_303/base/stock-303.BIN` | Kodak's factory `.303` update / dump (A3026; unpacked base: `stock-303.rbn`) |
| `stock304` | `targets/type_d_304/base/stock-304.BIN` | Kodak's factory `.304` update / dump (D0926; unpacked base: `stock-304.rbn`) |
| `stockE` | `targets/type_e/base/stock-401.BIN` | Kodak's stock G3026 `.401` update (unpacked base: `stock-401.rbn`) |
| `0dan0A` … `0dan0D` | `pldr\bases\0dan0<X>.BIN` | 0dan0's latest Type A/B/C/D builds ([github.com/0dan0/4reels](https://github.com/0dan0/4reels)) |

The patch-loader covers all 11 `use = patch` rows: `stockD`, `vdD`, `fw270`, `fw271`, `fw272`, `fw280`,
`fw292`, `fw295`, `stock303`, `stock304` and `stockE` (the `0dan0` rows are probe-only). A base is matched
to the target group with the same unpacked size, and the card records which target/mod belongs to each
base.

Type E is also a patch base. Unlike the Type D builds, its mod runs from a runtime blob in the freed
splash-dedupe slot: the loader patches the installed `.401`, copies `mod.bin` to `0x80336f20`, zeroes the
scratch block at `0x80345000`, and starts the firmware. The card loader records which mod belongs to each
base (`base_mod[hit]`), so Type E's blob is never applied to Type D or unknown firmware. Combining target
groups (universal) keeps each base matched to the target with the same unpacked size and skips any base
whose size has no target.

A missing file is skipped with a warning. For the patch-loader, that means units with that firmware boot
unpatched. A file with the wrong SHA256 stops the build. Keep the order of the lines, because the probe's
screen numbers follow it.

**Adding a patch base**: add a line with use `patch`, and the file. The new base must have the same unpacked
size as the target and a fingerprint of its own. The build checks both, and checks that applying its patches
gives exactly the target. For a firmware with a different code layout, a full-image patch is still correct,
because every differing word is replaced. But check that the unit's settings memory means the same thing to
both firmwares.

## The emulator test

`tools/emu_pldr.py` runs either program in a MIPS emulator (unicorn, `pip install unicorn`). It uses the real
bootloader taken from a flash dump of a Type D unit, so the bootloader check runs against real code and the
real decompressor unpacks the firmware. The SPI controller model accepts only READ (`0x03`). The timer counts
only while enabled, as on the hardware. The tests:

- **Each known firmware** in the dump's firmware area: RAM must end up byte-identical to the expected image.
  For the patch-loader that's the target, plus that group's runtime blob at its linked address and its
  cleared scratch block when it has one; for the probe, the firmware with its screen. The emulator checks
  the blob copy and scratch zeroing per case, and the universal test covers both Type D and Type E bases
  plus the unknown path.
- **An unknown (altered) firmware**: its code on the "Unknown firmware" screen, not patched, no pause.
  Without a start-up picture: a pause, then it starts unchanged.
- **Another bootloader**: their own flash read and unpack, no bootloader call. With corrupted flash data:
  they stop and don't start the firmware.
- **Every test**: no flash write is ever attempted.

A flash dump is a 4 MB read of the unit's SPI flash chip (U14, a Macronix MX25L3233F-class chip), made with
a SOIC-8 clip and a 3.3 V SPI reader. The dump contains Kodak's bootloader and firmware, so it isn't
committed. Without a dump, the test is skipped, and the patch-loader's `manifest.txt` says so.

## Safety

- Only the card is written. Neither program writes flash. They read it only with the bootloader's read
  routine, or with the READ command; the emulator test fails on anything else.
- **The dumper writes the SD card**, not the flash: it allocates or overwrites a 4 MiB `DUMP.BIN` and updates
  FAT32 metadata (FAT, root directory, FSInfo). Use a spare card. Do not post `DUMP.BIN` publicly: it is the
  whole flash, including settings and calibration data.
- If anything doesn't check out, they stop with a black screen. Remove the card and the unit boots its
  installed firmware.
- `FWDV280.BIN` on the same card wins: that boot flashes it, and the card file runs from the next boot on.
- **Never put `LDDV280.BIN` on a card.** That name makes the bootloader rewrite itself. `deploy.ps1` refuses
  a card that has one.

How it works in detail (bootloader addresses, handoff block, SPI controller): [../docs/TECHNICAL.md](../docs/TECHNICAL.md#bootloader-and-the-patch-loader).
