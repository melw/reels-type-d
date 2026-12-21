# User guide

## Running in test mode from the card (default distribution)

The primary, recommended way to run and distribute the mod is **test mode** (T-mode) via the
**universal card loader** `FW96658T.BIN`. One file works on supported installed firmware across Type D
(`.302`, including videodoctor's build and FW 270–295, factory `.303` and `.304`) and Type E (`.401`).
At power-on it reads the installed firmware, patches the matching build in RAM, and starts it. **It
never writes the SPI flash**, so the installed firmware stays untouched and removing the card returns
the unit to it.

1. Use a **FAT32** microSD card of **32 GB or less**.
2. Copy `FW96658T.BIN` to the card root. **Remove `FWDV280.BIN` from the root first:** if it is there, the
   bootloader flashes it instead of running the card file. No `NVTDELFW` folder is needed.
3. Safe-eject the card. With the Reels **powered off**, insert the card and power on. Booting from the card
   takes slightly longer than booting from flash.
4. Check the `FW <N>` number on the start-up screen / OSD. The mod runs while the card (or the file) is
   present.
5. To go back to the installed firmware, remove the card (or delete `FW96658T.BIN`) and cold-boot.

Unknown installed firmware is left unchanged: the card shows `Unknown firmware` briefly, then starts the
installed firmware normally. If the card program stops or the screen stays black, remove the card and
cold-boot the unit; the installed firmware still boots. **Never put `LDDV280.BIN` on a card.**

The universal card carries the per-target builds: `.303` and `.304` units have the runtime `Res` switch in
the REC menu; `.302` units (including videodoctor's base and FW 270–295) use the fixed `type-d` build
resolution (1600×1200 by default); Type E (`.401`) uses x4 bitrate, 18 fps, fixed resolution, and
temporary settings that reset at each power-on. Type D settings are saved as usual. See
[BUILDING.md](BUILDING.md#universal-card-loader-default-distribution) for what is in each target build.

## Flashing (permanent install)

The universal card loader above needs no flashing. Flash only if you want the mod permanently in the
unit's own firmware (for example the `type-d-stock` build, which is not part of the universal card).

You need a **FAT32** microSD card of **32 GB or less**. The bootloader can't read exFAT, which is what
Windows gives larger cards by default.

1. Copy `FWDV280.BIN` to the card root.
2. Create an **empty folder** named `NVTDELFW` on the card root. It tells the bootloader to delete the
   file after flashing. Without it, the unit reflashes on every boot.
3. **Safe-eject** the card. Pulling it without ejecting can leave the file incomplete, and the
   bootloader then silently skips it.
4. With the Reels **powered off**, insert the card and power on.
5. The power LED lights and the screen stays black for about 30 s while it flashes. **Do not cut the
   power.** It then boots into the new firmware.
6. Check the build number: the start-up screen shows it at the bottom (`Vers: FW <N> Type D` and the
   build date), and it is always in the top right of the screen as `FW <N>`. If the start-up screen 
   still shows an older number, or "Type D - WIP", the new file wasn't flashed.

If the old build still boots, look at the card. If `FWDV280.BIN` is still there, the flash never ran.
See [BUILDING.md: It didn't flash](BUILDING.md#it-didnt-flash).

**Going back:** flash an older build, or videodoctor's original `FWDV280.BIN`, the same way. The mod
never touches the boot path, so a bad build can always be reflashed from the card.

Your settings normally survive reflashing, because they live in the unit's settings memory, not in
the firmware.

## Card tools (diagnostics, no flashing)

The type probe and SD flash dumper are diagnostic card programs that run from `FW96658T.BIN` without
touching the SPI flash:

- **Type probe** shows the installed firmware type, code and `Ver:` string. It is the quickest way to
  identify a unit. See [PROBE.md](PROBE.md).
- **SD flash dumper** reads the 4 MB SPI flash and saves it as `DUMP.BIN` on the card. Keep the dump
  private: it contains settings and calibration data. See [DUMPER.md](DUMPER.md).

`FWDV280.BIN` on the same card wins, so remove it before running any card file. The universal mod loader,
probe and dumper all use the filename `FW96658T.BIN`; put only one on the card.

## The screen

Everything is drawn in the black border to the right of the picture, so nothing covers the film. Colour
only groups the rows. Every value has a text label.

**In preview:**
```
Edit in REC      reminder: settings can only be changed while recording
WB gains:
 689,256,204     white balance gains (red, green, blue)
Res:1600x1200    capture resolution (std 1600x1200; native builds 1728x1296)
Gain:...         sensor gain
Exp:...us        exposure time (ends in M when exposure is manual)
Date:
 1984-09-01      date that will be written into recordings
```

**While recording**, the same list becomes the settings menu:
```
Frm:1234         frames encoded so far
WB gains:
[689],256,204    [ ] = the value you are editing
FPS: 18          frame rate written into the file
Res:1728x1296    capture resolution (stock-base Type D; changes after the take stops)
BR: x4           bitrate multiplier
ASt: ON          reel-end auto-stop (off (M) while exposure is manual)
Qp:22/16 f-      encoder Qp now / lowest this recording, then the Qp floor setting (- = off)
Sz:180/420K      encoded frame size now / largest this recording
Cum:312M         total encoded so far
Gain:...
Exp:...us A      exposure: A = auto, M = manual
Date:
 1984-09-01
Reset
```

`Qp`, `Sz` and `Cum` stay on screen after a recording ends. The `[ ]` brackets and the `Reset` row
disappear, and `Edit in REC` returns at the top. If anything ever goes wrong, a photo of the screen
with the `FW` number is the most useful thing you can post.

## The menu

The menu **only works while recording.** In preview the stock firmware owns the buttons, so the mod
can't use them there. The easy way: start a short throwaway recording, set everything up, stop, then
capture for real. **Settings are saved** and survive a power cycle on Type D builds; Type E card builds
currently keep them in cleared scratch, so they reset at each boot.

| button | action |
|---|---|
| **Up / Down** | move between settings (wraps around) |
| **Left / Right** | big step: white balance in 16s, year in 10s |
| **Minus / Plus** | fine step, one at a time |
| OK, Back | unchanged: stop recording / back |

Every press counts, even quick taps, but the value on screen can take a moment to catch up.

The `[ ]` brackets mark the value being edited.

| setting | values | default | notes |
|---|---|---|---|
| **WB** R, G, B | 16–999 each | stock auto WB | Applied live, so you see the result straight away. The first press takes the current gains as its starting point, so nothing jumps (or 689,256,218 if the current gains look invalid) |
| **FPS** | 16 / 18 / 24 (stock-base Type D also offers 20) | 18 | Playback rate written into the file. Takes effect on the **next** recording |
| **Res** | 1728x1296 (native) / 1600x1200 (std) | 1728x1296 on `type-d-stock`, `type-d-303`, `type-d-304` (Type E, videodoctor Type D: fixed at build) | Shown only on the stock-base Type D targets (`type-d-stock`, `type-d-303`, `type-d-304`). Applies after the current recording stops, before the next one starts; saved across power cycles. `Reset` returns to the build default |
| **BR** | x1 / x2 / x4 | x4 | x1 ≈ 8 Mb/s (stock), x2 ≈ 16, x4 ≈ 32; the *file* bitrate scales with FPS (x2 is ≈15.5 Mb/s at 18 fps, ≈20.6 at 24), but FPS does not change how fast the card has to absorb data — only BR and resolution do. Takes effect on the next recording. |
| **ASt** | ON / OFF | ON | Reel-end auto-stop. Turn it OFF if very faded or thin film gets stopped early |
| **QpF** (the `f` value on the Qp row) | - (off), 15–22 | off | Advanced: leave it off. See below |
| **Exp** | A (auto) / M, 20–33000 µs | A | See "Manual exposure" below |
| **Date** | 1980-01-01 … 2100-12-31 | 2026-01-01 | Date stamp for new recordings. This only writes the date into the RTC; there is no time-of-day setting and the RTC is not battery-backed, so the file's clock time is not synced to real time (and resets across power cycles). |
| **Reset** | press any adjust button | | Everything back to the defaults above, WB back to stock auto, exposure back to A |

**Qp floor (QpF).** Experimental. This sets a minimum for the encoder's quantiser. Off means stock
behaviour. At x4 the encoder wants to go down to about Qp 15. Can cause stalls (`REC STALLED`) on x4 BR.
It is safer at x1/x2.

**Manual exposure (Exp).** Use it when the picture pumps light/dark every few seconds, typically on
dense or dark film. On such film the stock auto exposure only allows a few fixed steps (8333 and 16666
µs) and flips between them.
- On the `Exp:` row, the first press of any adjust button switches to manual (`M`) at the current
  exposure, so the picture doesn't jump.
- **+/−** adjust by about 6 %, **Left/Right** by one stop (half or double). Try values between the
  steps, e.g. 10000–12000.
- **Back to auto:** press Left or − at the lowest value (20), or use `Reset`.
- The setting is **saved**, so a unit stays in manual after a power cycle until you switch it back. The
  `M` at the end of the `Exp:` row shows it.
- **In manual the reel-end auto-stop is off** (`ASt: off (M)`), because it relies on the auto
  exposure. Stop the recording yourself at the end of the reel. Back in auto, your `ASt` setting
  returns after about 20 s.

## Automatic stops

Both stops halt the film motor and **close the file properly**, so the footage up to that point is
saved.

**Reel end** (`ASt: ON`). Once real footage has been seen, the mod watches the auto exposure. When it
sees the bare white backlight for 20 frames in a row (about 10 s), i.e. the film has run out, it
shows:
```
BLANK FRAMES        (with a live count)
STOPPING REC
```
then stops, and shows `REEL ENDED / AUTO-STOPPED / FILE SAVED`. The grey leader at the start of a
reel can't trigger it.

**Recording stall** (always on). If no new frame gets encoded for about 8 s:
```
! REC STALLED
NO NEW FRAMES
STOP REC NOW
```
After about 12 s it stops by itself and shows `REC STALLED / AUTO-STOPPED / FILE SAVED`. Common causes:
a slow or failing card, a Qp floor set too high at x4, or a single extremely grainy, bright shot in
**manual exposure at x4**. That last one produces frames too large for the encoder: `Qp:` shows 10, and
the second number on the `Sz:` row (the largest frame so far) is far above the usual ~250K. If it always
stalls at the same spot on one reel, record that reel at x2, or use Auto exposure at x4.

## Tips

- **SD card:** use a good-quality FAT32 card (V10/U1 or better).
- **Long reels:** FAT32 can't store files over 4 GB. At x4 that is roughly 18,000 frames, about
  17 minutes of playback at 18 fps. Runs past ~3.8 GB haven't been tested. For longer reels,
  consider x2 or split the recording in half.
- **Sharpness** is optical: clean the lens and the film gate. The firmware can't sharpen a blurry
  image.
- **Resolution:** two encode sizes:
  - **1600x1200 (`std`)** — cropped to the picture;
  - **1728x1296 (`native`)** — the whole film gate, sprocket holes included, with slightly more grain
    and detail.

  On **`type-d-stock`**, **`type-d-303`** and **`type-d-304`** the `Res` menu row switches between them
  at runtime. Those targets start on native 1728x1296 unless built with `--resolution std`; the choice
  is saved across power cycles, and `Reset` returns to the build default. A switch made while recording
  takes effect after that recording stops, so the current file keeps the size it started with. Only the
  encode-mode table is switched; the stock geometry getter runs unchanged at both sizes and the
  videodoctor crop clamp is not applied.

  On **`type-d`** (videodoctor's base) and **`type-e`** (`.401`) the size is fixed at build time by
  `--resolution std|native` and there is no `Res` menu row. Both default to `std`. See
  [BUILDING.md](BUILDING.md).

## Troubleshooting

| symptom | what to do                                                                                                                                                                                 |
|---|--------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------|
| Flashed, but the old build still boots | See [It didn't flash](BUILDING.md#it-didnt-flash)                                                                                                                                          |
| Buttons do nothing in preview | Expected. The menu only works while recording (`Edit in REC` at the top of the list)                                                                                                       |
| Very dark picture, `WB gains` near 000,000,000 | Start a recording and use `Reset` (FW 272+ ignores invalid saved WB values)                                                                                                                |
| Reels of faded or thin film stop early with `REEL ENDED` | Set `ASt: OFF`                                                                                                                                                                             |
| `REC STALLED` | Try another card. Check `QpF` is off. Always at the same spot on one reel in manual exposure at x4: record it at `BR: x2`, or use Auto exposure                                            |
| Picture pumps light/dark every few seconds, `Exp:` jumps between 8333 and 16666 | Use manual exposure (`Exp` row), e.g. 10000–12000                                                                                                                                          |
| The reel ended but recording didn't stop | Check the `Exp:` row: in manual (`M`) the reel-end auto-stop is off                                                                                                                        |
| In frame adjust, the position stops short of the edge at the widest zoom | Expected. At the three widest zoom steps the frame position is limited (±22, ±20, ±18) so the picture stays on the sensor. Older firmware, and stock, showed corrupted screen instead |
