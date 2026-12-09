# SD flash dumper

The SD flash dumper is the card program `FW96658T.BIN`. It reads the whole 4 MB SPI flash, writes a copy to
`DUMP.BIN` on the SD card, shows a status screen, then starts the installed firmware. It never writes the
SPI flash.

**Use a spare FAT32 card.** The dumper writes FAT32 metadata (FAT, root directory, FSInfo) and may delete
an existing `DUMP.BIN` that is not exactly 4 MiB. Do not use a card whose contents you cannot lose.

## What the screen shows

```text
SPI Flash Dumper v<N>
TYPE D
Dump OK (4 MB saved)
Code: CD836910-E08DAC
Ver: DV280N.Q1L53.KAYG23.302
```

The heading is the dumper version. `Type`, `Code` and `Ver:` describe the installed firmware, like the
[type probe](PROBE.md). `TYPE D (?)` is the D-family `.303`/`.304` group (A3026 `.303` and D0926 `.304`);
other more recent builds such as `.401` show `UNKNOWN`.

## Requirements

- A Kodak Reels unit whose bootloader runs `FW96658T.BIN` from the card.
- A FAT32 card with at least 8 MB free.
- A spare card: this build writes FAT32 metadata and may delete an existing `DUMP.BIN` that is not exactly
  4 MiB.
- No `FWDV280.BIN` in the card root: it would be flashed instead of running the dumper.
- Only one `FW96658T.BIN`: the probe and dumper share the same filename.

## Use

1. Format the card as FAT32 (32 GB or less).
2. Copy `FW96658T.BIN` to the card root.
3. Safe-eject, power the unit fully off, insert the card and power on.
4. Wait a few seconds. The status screen appears, `DUMP.BIN` is written, then the installed firmware starts
   normally.

Do not switch the unit off while the dumper is running. A power loss during the create step can leave the
SD card in a bad state.

## Status messages

| message | meaning |
|---|---|
| `Dump OK (4 MB saved)` | The 4 MB dump is on the card. Check `DUMP.BIN` is exactly 4,194,304 bytes. |
| `No room for DUMP.BIN` | It read the flash and the card, but could not allocate 4 MiB. Nothing was written. The card is full, the root directory is full, or the FAT32 layout is not supported. Free space or reformat the card. |
| `SD dump write failed` | It could not read/write the card or parse the FAT32 filesystem. Nothing on the scanner was changed. Remove the card, power-cycle, and report it. |
| Black screen, or no start-up picture | The flash read or the firmware check failed, so it stopped. Remove the card and power-cycle; the scanner boots normally. If the dump step had already finished, `DUMP.BIN` may still be complete. |

The overwrite-only build (`--no-create`) does not create a file; when `DUMP.BIN` is missing or too small it
shows `No 4MB DUMP.BIN on SD` instead.

## After the dump

- Check that `DUMP.BIN` is exactly 4,194,304 bytes.
- **Do not post `DUMP.BIN` publicly.** It contains the whole flash, including settings and calibration
  data. A photo of the dumper screen is enough for a public report. Share the dump privately with the
  maintainer only if you are willing to do so.
- To compare two dumps, use `tools/dumpdiff.py`; see [BUILDING.md](BUILDING.md#comparing-dumps).

## Reporting a result

Include:

- the model name on the case (D, C, A3026, D0926, ...) and the firmware version on the normal
  start-up screen;
- the first five characters of the serial number only;
- a photo of the dumper screen (Type, Code and `Ver:` are all useful);
- the code shown, for example `CD836910-E08DAC`;
- `DUMP.BIN` size and SHA-256;
- whether the scanner booted normally afterwards;
- whether you have ever flashed a modified firmware, and which one.

## Limitations and warnings

- It dumps the whole 4 MB SPI flash.
- It creates `DUMP.BIN` if it is missing or not exactly 4 MiB; an existing exactly-4 MiB file is overwritten
  in place.
- It writes FAT32 filesystem metadata. Use a spare card.
- It does not write the SPI flash chip.
- A bad dump does not damage the scanner; reformat the card or use another one and try again.

## Recovery

Remove the card, or rename/delete `FW96658T.BIN`. The scanner boots the installed firmware from flash. The
dumper contains no flash-write code.

## Release file

The current release `FW96658T.BIN` is 198,672 bytes, SHA-256
`69db0e4659b6cc240fcdf99abacd5da8be92ae69df35deaddb02621dd8fe449b`.

## Build

```bash
python3 tools/make_dumper.py --out out/dumper/FW96658T.BIN --ver <N> [--dump <flash.bin>]
```

The default build creates `DUMP.BIN` when needed; `--no-create` builds the older overwrite-only variant.
`--ver <N>` sets the heading version (default is the current dumper version). `--dump` runs the emulator
tests against a 4 MB flash dump.

See [BUILDING.md](BUILDING.md#sd-flash-dumper) for the build steps and
[../pldr/README.md](../pldr/README.md) for the internals and emulator tests.
