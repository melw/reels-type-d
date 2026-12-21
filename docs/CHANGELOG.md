# Changelog

Build numbers are the on-screen `FW N`. Only released builds and milestones are listed. Numbers in
between were development and test builds. The top entry is the latest release. Where `Rebuild`
commands are given, running them on the release's commit reproduces the listed output; where a
SHA256 is shown, it matches exactly (see [BUILDING.md](BUILDING.md#reproducibility-check)).

## FW 320, type probe v13, SD flash dumper v4
Rebuild: `python3 build.py --target universal --build 320 --date 2026-12-22` -> `FW96658T.BIN` (281,744 B), SHA256 `9bce9d5862671eaa8a54900a1c30052bdd35e3ad777e1e2018de76d94d0db0d3`

- **Universal card loader (default distribution).** `build.py --target universal` builds one read-only `FW96658T.BIN` covering 11 installed bases across Type D (`.302`, `.303`, `.304`) and Type E (`.401`), patching the matching target in RAM and leaving unknown firmware untouched. Runs in test mode with no permanent flashing.
- **Type D stock-base targets (`.302`, `.303`, `.304`).** Added `type-d-stock` (`.302`), `type-d-303` (A3026), and `type-d-304` (D0926) to build directly on Kodak's factory firmware without videodoctor's base. Support for switching between 1728x1296 and 1600x1200 (`Res` menu) and 20 fps is included on these stock-base targets (`.303` and `.304` in the universal card; `.302` via `--target type-d-stock`).
- **Type E `.401` (G3026) support.** Adds full mod support for the `.401` firmware line, delivered in test mode via `FW96658T.BIN` (non-persistent scratch settings, 18 fps and x4 bitrate defaults). Includes an enlarged H.264 bitstream window so x4 recording completes full reels without stalling.
- **Type probe v13.** Recognises `.302`/`.303`/`.304` as `TYPE D` and `.401` as `TYPE E`, naming the matched factory base; see [PROBE.md](PROBE.md).
- **SD flash dumper v4.** Same updated `TYPE D` / `TYPE E` recognition while remaining read-only on SPI flash; see [DUMPER.md](DUMPER.md).

## Card tools: type probe v12, SD flash dumper v3
Rebuild: `python3 tools/make_probe.py --out out/probe/FW96658T.BIN --ver 12` and
`python3 tools/make_dumper.py --out out/dumper/FW96658T.BIN --ver 3`

- **Type probe v12.** Recognises which firmware or device version is in use.
  More details in: [PROBE.md](PROBE.md).
- **SD flash dumper.** New card program: reads the 4 MB SPI flash and saves it as `DUMP.BIN` on the
  card; it never writes the flash. The start-up screen shows type, code and `Ver:` like the probe.
  Use a spare card: it writes FAT32 metadata. **Do not post `DUMP.BIN` publicly.** For more details see:
  [DUMPER.md](DUMPER.md).
- **`tools/dumpdiff.py`.** Compares two flash dumps by region (loader, packed app, post-app, NVM/config), so
  a bad read is easy to distinguish from normal settings/counter drift.
- More about the card programs and the emulator tests: [../pldr/README.md](../pldr/README.md).

## FW 295
Rebuild: `.\build.ps1 -Build 295 -Date 2026-11-22`, SHA256
`32ceee0440de58cd0784ffb944ab56b5c63bbf70009812890c67005445861226`

- **24 FPS support.** In recording mode it's possible to toggle now between 16/18/24 frames per second.
- **Card only mode.** Build and deploy with `-Card` to generate **`FW96658T.BIN`** - this build never
  flashes anything on the device, it is executed at boot as long as the bin file is kept on the SD card.
- **Type probe.** Experimental Type probe that launches in Card mode and attempts to detect which
  firmware or device type you're running.
- For more information on the Card mode and Type probe, see [../pldr/README.md](../pldr/README.md)

## FW 292
Rebuild: `.\build.ps1 -Build 292 -Date 2026-11-15`, SHA256
`c82aa2cf95297e809ef4aa3009cd717134bd69b6feffc2384901f54f882e4387`

- **Fixed: Corrupt screen when zooming out in frame adjust.** This is a bug in Kodak's own firmware. With
  the frame position near an edge, zooming out pushed the picture window off the sensor, and the preview
  and the recording showed color bars or stripes. At the three widest zoom steps the usable frame
  position is smaller (±22, ±20, ±18 instead of ±24); the position is now kept inside that range when
  you zoom, so the picture stays clean. A unit that was left in a bad state is also repaired at startup.
  Checked on both the standard and the native build.
- **Fixed: quick button presses getting lost in the menu.** The menu now counts every press the stock
  key driver reports, so even rapid taps all register. The value on screen can still update a fraction
  of a second later.
- Builds 281–291 were shared for internal testing only.

## FW 280
Rebuild: `.\build.ps1 -Build 280 -Date 2026-11-10`, SHA256
`be659c6552a7df370efb8b18de0590d39d95b92331d3d59f356071c9b29982ac`

- **Manual exposure.** The `Exp:` row in the menu switches between `A` (auto, stock behaviour) and
  `M` (manual). The first +/− or Left/Right press switches to manual at the current exposure. +/− then
  adjusts by ~6 % and Left/Right by one stop. One more Left/− at the minimum (20 µs), or `Reset`,
  returns to auto. The setting is saved across power cycles.
- **Reel-end auto-stop is off in manual** (it relies on the auto exposure). The menu shows
  `ASt: off (M)`. Your ASt setting comes back when you return to auto, after a ~20 s settling time.
- **The auto-exposure calculation is paused in manual.**
- **New boot splash:** a feature summary with the build number and build date.
- Builds 273–279 were shared for internal testing only.

## FW 272
- **Clearer menu state:** the `[ ]` brackets and the `Reset` row are shown only while a recording is
  running. Outside recording, `Edit in REC` at the top of the list says where editing works. Previously
  the brackets stayed visible in preview after a recording, which looked like a live menu.
- The date brackets no longer show in plain preview.
- **WB hardening:** saved WB values are used only if all three are 16–999; otherwise stock WB applies.
  This fixes a unit whose settings memory made the mod apply ~0 gains (very dark picture,
  `WB gains 000,000,000`). The first WB edit starts from 689,256,218 if the live gains are invalid, and
  edits stop at 16 instead of 0.

## FW 271
- **Build number on the boot splash:** "Type D - FW 271" instead of "Type D - WIP". The splash is shown
  by stock code before the mod runs, so it confirms which file was actually flashed. Otherwise identical
  to 270.

## FW 270
Rebuild (commit `391530a`): `.\build.ps1 -Build 270 -NoSplash`, SHA256
`7bcb6f01b51e6b1fd4ca5d5764b3c2ca17be36bd523ff0bf4fd63ceadc5ed276`

- **OSD flicker fixed.** The OSD no longer disappears when the REC dot blinks.
- **Stall thresholds corrected** back to 20/30 OnTimer ticks (~8 s warning, ~12 s stop).
- Diagnostic erase counters built in but hidden (`DIAG_ERASE`).

## FW 265
- **Hard freeze fixed** (root cause: `jr $k1` in the OnTimer trampoline).
- **Qp floor off by default.** At x4 the old floor pinned the rate control and caused stalls.
- **Bitrate menu** (`BR`): x1 / x2 / x4, default x4.
- **Menu reworked:** `[ ]` marks the value being edited. Left/Right = coarse, +/− = fine.
- `CARD STALLED` renamed **`REC STALLED`**. It detects "no new frames", which isn't always the card.
- **Build number on screen** (`FW N`, top right).

## Earlier milestones
- **Reel-end auto-stop toggle** (`ASt`), for faded or thin film that looked like the end of the film.
- **On-screen diagnostics**: `Qp` now/lowest, `Sz` frame size now/largest, `Cum` total. They stay on
  screen after a stop or freeze.
- **Reel-end auto-stop**: exposure-based blank-frame detection, then a clean stop with the file saved.
- **Clean stop on stall**: a stalled recording stops and saves instead of running the film off the reel.
- **Recording date** setting (1980–2100), with the RTC epoch moved from 2000 to 1980.
- **Selectable frame rate** 18 / 16 fps.
- **Settings menu with NVM persistence**; manual white balance, live in the preview.
- **Card-stall warning.**
- **OSD on Type D**: draws into the display pool, in the right border.
- **Picture quality**: bitrate x4, FilmGrain off, 3D noise reduction on. 1600×1200 by default, native
  1728×1296 as a build option.
- Based on **videodoctor's Type D firmware** (1600×1200, 18 fps, working auto exposure).
