# Type probe

The type probe is the card program `FW96658T.BIN`. The bootloader loads it into RAM at power-on; it reads
the installed firmware and replaces the start-up picture with a short report. It never writes the SPI flash
and does not patch the firmware. Remove the card (or the file) and the scanner boots its installed firmware
again.

The probe names the firmware, not the hardware. A Type D unit flashed with an A3026 app reports the A3026
app.

## What the screen shows

```text
Type probe v<N>
TYPE D
reels-type-d FW 292
Code: CD836910-E08DAC
Ver: DV280N.Q1L53.KAYG23.302
```

- **Type** is `TYPE A`, `TYPE B`, `TYPE C`, `TYPE D`, `TYPE D (?)` or `Unknown firmware`.
- **Name** under the type identifies the firmware, for example `reels-type-d FW 292`, `Kodak stock firmware`
  or `A3026 factory`.
- **Code** is the unpacked firmware word sum and the low 24 bits of its size, `SSSSSSSS-ZZZZZZ`. The same
  code means the same firmware.
- **Ver:** is the factory `DV280N...` string scanned from RAM.

`TYPE D (?)` is the D-family `.303`/`.304` group: A3026 `.303` and D0926 `.304`. They are very close to
Type D `.302` but are not the stock `.302` build. Other more recent builds such as `.401` show
`Unknown firmware`.

If the firmware is not recognised, the screen shows `Unknown firmware`, or a family-size guess such as
`Unknown (size: Type C)` when the unpacked size matches a known family. The code and `Ver:` are still
shown, and are the useful part to report.

## Use

1. Format the card as FAT32 (32 GB or less).
2. Put `FW96658T.BIN` in the card root.
3. Remove `FWDV280.BIN` from the root; it would be flashed instead of running the probe.
4. Safe-eject, power the unit fully off, insert the card and power on.
5. The probe screen replaces the start-up picture; the installed firmware starts normally afterwards.

A black screen, or the normal start-up picture unchanged, means the probe could not read or identify the
image. Remove the card and power-cycle; the normal firmware still boots. Make sure `FWDV280.BIN` is not on
the card when testing the probe.

## Reporting a result

Include:

- the model and the first five characters of the serial number only;
- the Type, Code and `Ver:` shown;
- a photo of the screen;
- whether the unit booted normally afterwards;
- whether you have ever flashed a modified firmware, and which one.

The probe does not dump the flash. Use the [SD flash dumper](DUMPER.md) if you want to save a full image.

## Release file

The current release `FW96658T.BIN` is 227,552 bytes, SHA-256
`6bf2f18bc32847bb2d82a1ab432d8178ade778d1ace55141ff7565db41d57cff`.

## Build

```bash
python3 tools/make_probe.py --out out/probe/FW96658T.BIN --ver <N> [--dump <flash.bin>]
```

`--ver <N>` sets the heading version (default is the current probe version). `--dump` runs the emulator
tests against a 4 MB flash dump. For device testing, `--exclude NAME` treats a known firmware as unknown
and `--badsig` acts as if the bootloader were not Type D.

See [BUILDING.md](BUILDING.md#type-probe) for the build steps and [../pldr/README.md](../pldr/README.md)
for the internals and emulator tests.
