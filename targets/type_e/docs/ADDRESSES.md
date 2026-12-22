# Type E `.401` address map

This is the working map from the Type D (`.302`) mod to the Type E (`.401`) G3026 firmware. It was
built with `tools/sigmap.py` (instruction-shape and function alignment) and then checked against the
stock word at every hook/patch site. The target module uses these values; the Type D values remain
the defaults in `src/osdmenu.c`.

Base: `targets/type_e/base/stock-401.rbn`, 14,712,716 B (`0xE07F8C`), SHA256 `09c64ddc…d5ed76`.

## Mapping rules found

| kind | shift | evidence |
|---|---|---|
| `.text` / functions | function-specific | shape + function alignment |
| BSS / globals | **−0xE20** | every scanned `lui`+use pair: D `0x80E0A9B0` → G `0x80E09B90`, D `0x80E0A3C8` → G `0x80E095A8`, … |
| loaded-image data | **−0xE28** | encoder mode table D `0xDDC708` → G `0xDD B8E0`; motor-stop table D `0xDDC670` → G `0xDDB848` |

The uniform −0xE20 BSS shift also maps the Type D settings struct `0x80E0ADA4` to
**`0x80E09F84`** in `.401`. Stock `.401` has the same settings/validator layout as stock `.302`: the
validators access the same offsets (`0x3d4`, `0x3e0`–`0x3f4`, `0x3f8`, `0x4b4`–`0x4c0`), and stock
uses only words 0–4 (plus far-offset words 301–304). Words 5–17 are therefore free for the mod's
settings, mapped directly from the Type D layout. They read 0 on a fresh unit and every value is
range-checked on load, so a fresh unit falls back to defaults and **settings persist across power
cycles**. Scratch at `0x80345000` holds only runtime state.

## Hook sites

Every site below was checked: the stock `.401` word is what `install_hooks()` asserts before
patching.

| function | Type D | Type E | stock `.401` word | becomes |
|---|---|---|---|---|
| WB call → `osd_main` | `0x2B7C90` | `0x2B7B98` | `0C0ADEA1` (`jal 0x802B7A84`) | `jal osd_main` |
| frame rate A | `0x1F20C8` | `0x1F2134` | `3407EA60` (`li a3,0xEA60`) | `jal fps_stub` |
| frame rate B | `0x1F20CC` | `0x1F2138` | `ACA70000` (`sw a3,0(a1)`) | `nop` |
| bitrate | `0x240588` | `0x2405F4` | `000318C0` (`sll v1,v1,3`) | `j bitrate_stub` |
| RC Qp A | `0x241074` | `0x2410E0` | `2A85000A` (`slti a1,s4,10`) | `j qpfloor_stub` |
| RC Qp B | `0x241078` | `0x2410E4` | `2403000A` (`li v1,10`) | `nop` |
| OnTimer A | `0x11E344` | `0x11E35C` | `27BDFF08` (`addiu sp,sp,-0xF8`) | `j my_ontimer` |
| OnTimer B | `0x11E348` | `0x11E360` | `00C03821` (`move a3,a2`) | `nop` |
| compose blit | `0x10BC70` | `0x10BC90` | `0C043061` (`jal 0x8010C184`) | `jal wrap_compose` |
| AE set_exp 1 | `0x2B6950` | `0x2B6868` | `0C077E6E` (`jal 0x801DF9B8`) | `jal ae_exp_hook` |
| AE set_exp 2 | `0x2B6C50` | `0x2B6B60` | `0C077E6E` | `jal ae_exp_hook` |
| AE set_exp 3 | `0x2B6F10` | `0x2B6E18` | `0C077E6E` | `jal ae_exp_hook` |
| AE set_exp 4 | `0x2B70D4` | `0x2B6FDC` | `0C077E6E` | `jal ae_exp_hook` |
| AE set_gain 1 | `0x2B697C` | `0x2B6894` | `0C077E2A` (`jal 0x801DF8A8`) | `jal ae_gain_hook` |
| AE set_gain 2 | `0x2B6C7C` | `0x2B6B8C` | `0C077E2A` | `jal ae_gain_hook` |
| AE set_gain 3 | `0x2B6F20` | `0x2B6E28` | `0C077E2A` | `jal ae_gain_hook` |
| AE set_gain 4 | `0x2B70E4` | `0x2B6FEC` | `0C077E2A` | `jal ae_gain_hook` |
| AE calc | `0x2B6BDC` | `0x2B6AEC` | `0C079230` (`jal 0x801E48C0`) | `jal ae_calc_hook` |
| zoom apply | `0x114DDC` | `0x114DD0` | `0C047AAF` (`jal 0x8011EABC`) | `jal zoom_apply_hook` |

### Stub return addresses

A `j` hook replaces one instruction and its delay slot still runs, so each stub jumps back two words
after its site.

| stub | Type D site → return | Type E site → return |
|---|---|---|
| `bitrate_stub` | `0x240588` → `0x80240590` | `0x2405F4` → **`0x802405FC`** |
| `qpfloor_stub` | `0x241074` → `0x8024107C` | `0x2410E0` → **`0x802410E8`** |
| OnTimer trampoline | resumes `0x8011E34C` | resumes **`0x8011E364`** |

### OnTimer frame difference

`.401` does **not** have the Type D prologue:

```
D 0x11E344: 27BDFF10  addiu sp,sp,-0xF0
D 0x11E348: AFBE00E8  sw    $30,0xE8(sp)      <- delay slot
D 0x11E34C: ...                               <- resume
```

Instead:

```
E 0x11E35C: 27BDFF08  addiu sp,sp,-0xF8
E 0x11E360: 00C03821  move  a3,a2             <- delay slot
E 0x11E364: AFBE00F0  sw    $30,0xF0(sp)      <- resume
```

The trampoline must therefore reproduce `addiu sp,-0xF8` **and** `move a3,a2`, then jump to
`0x8011E364`. `src/osdmenu.c` gets this through `ONTIMER_FRAME_ASM` / `ONTIMER_PRE_ASM` /
`ONTIMER_RET_ASM`.

## Constant patches

| what | Type D | Type E | stock → patched |
|---|---|---|---|
| FilmGrain off | `0x2F1C60` | `0x2F1B68` | `8C840000` → `00002021` |
| 3DNR forced on | `0x2B9D0C` | `0x2B9C14` | `1202001B` → `1000001B` |
| RTC epoch 1980 | `0x06A2C4` | `0x06A2C4` | `000FA021` → `000F7821` |
| encode width | `0xDDC718` | `0xDDB8F0` | `0x6C0` (1728) → `0x640` (1600) for `std` |
| encode height | `0xDDC71C` | `0xDDB8F4` | `0x510` (1296) → `0x4B0` (1200) for `std` |
| SMR ring size A | — | `0x1AC0A4` | `2484FFFF` (`addiu a0,a0,-1`) → `2484FFFD` (`-3`, −2 MiB ring / +2 MiB bitstream) |
| SMR ring size B | — | `0x1AC550` | `2484FFFF` (`addiu a0,a0,-1`) → `2484FFFD` (`-3`, −2 MiB ring / +2 MiB bitstream) |

**SMR bitstream window:** stock `.401` sizes its SMR ring at 41 MiB (vs Type D 37 MiB), leaving only a
12.365 MiB H.264 bitstream window (`576 KiB` smaller than Type D), which overflowed at `Frm 59` under x4
just before the 60-frame wrap and triggered `stop(30)`. Patching both ring-sizing sites from `-1` to `-3`
trims 2 MiB from the ring (41→39 MiB, still +2 MiB over Type D) and gives it to the bitstream window
(14.365 MiB).

**Resolution:** stock `.401` already encodes **1728×1296**, i.e. the Type D “native” size. There is
no 1600-width clamp to remove: the mapped geometry site `0x2BFDB8` already contains `li a0,0x30`,
where Type D has `jal 0x8033AEC4`. So `--resolution native` leaves the table alone and
`--resolution std` writes the smaller pair; no geometry patch is needed.

## Functions (`DEFSYMS`)

| symbol | Type D | Type E |
|---|---|---|
| `orig` (stock WB) | `0x802B7B7C` | `0x802B7A84` |
| `resolve` | `0x80006500` | `0x80006500` |
| `set_exp` | `0x801DF99C` | `0x801DF9B8` |
| `set_gain` | `0x801DF88C` | `0x801DF8A8` |
| `ae_calc` | `0x801E4854` | `0x801E48C0` |
| `fa_apply` | `0x8011EAA0` | `0x8011EABC` |
| `fa_set_x` | `0x801263A8` | `0x801263C4` |
| `fa_set_y` | `0x8012640C` | `0x80126428` |
| `setdate` | `0x80069EA0` | `0x80069EA0` |
| `FULL_STOP` | `0x801203A0` | `0x801203BC` |
| compose blit | `0x8010C164` | `0x8010C184` |
| motor-stop table | `0x80DDC670` | `0x80DDB848` |

## Globals

All BSS addresses shift by −0xE20; the two data-table addresses shift by −0xE28.

| meaning | Type D | Type E |
|---|---|---|
| button code (uncached) | `0xA0E8B7D0` | `0xA0E8A9B0` |
| button hold | `0xA0E8B7DC` | `0xA0E8A9BC` |
| key callback pointer | `0x80E8B7E0` | `0x80E8A9C0` |
| WB R/G/B | `0x80F9075C/60/64` | `0x80F8F93C/40/44` |
| WB shadow R/G/B | `0x80F90768/6C/70` | `0x80F8F948/4C/50` |
| `FA_TYPE` | `0x80E09F24` | `0x80E09104` |
| `FA_PARAMS` | `0x80E09F3C` | `0x80E0911C` |
| `AE_FLAGS` | `0x80F8245C` | `0x80F8163C` |
| AE own exposure | `0x80F82584` | `0x80F81764` |
| AE mode | `0x80F8258C` | `0x80F8176C` |
| AE exposure (µs) | `0x80F82594` | `0x80F81774` |
| AE gain | `0x80F82598` | `0x80F81778` |
| encoder ctx pointer | `0x80E974DC` | `0x80E966BC` |
| movie state | `0x80E0A624` | `0x80E09804` |
| display pool handle | `0x80E08DF0` | `0x80E07FD0` |
| encode mode table | `0x80DDC718/1C` | `0x80DDB8F0/F4` |
| settings struct base | `0x80E0ADA4` | `0x80E09F84` (persistent settings) |

The settings fields used by the mod map as:

| field | Type D | Type E (settings struct) |
|---|---|---|
| `NVM_R` | `0x80E0ADB8` | `0x80E09F98` |
| `NVM_G` | `0x80E0ADBC` | `0x80E09F9C` |
| `NVM_B` | `0x80E0ADC0` | `0x80E09FA0` |
| `NVM_YEAR` | `0x80E0ADC4` | `0x80E09FA4` |
| `NVM_MON` | `0x80E0ADC8` | `0x80E09FA8` |
| `NVM_DAY` | `0x80E0ADCC` | `0x80E09FAC` |
| `NVM_FPSN` | `0x80E0ADD0` | `0x80E09FB0` |
| `NVM_AST` | `0x80E0ADD8` | `0x80E09FB8` |
| `NVM_BR` | `0x80E0ADDC` | `0x80E09FBC` |
| `NVM_QPF` | `0x80E0ADE0` | `0x80E09FC0` |
| `NVM_AEXP` | `0x80E0ADE4` | `0x80E09FC4` |
| `NVM_AGAIN` | `0x80E0ADE8` | `0x80E09FC8` |

## Scratch / runtime layout

`targets/type_e_cfg.h` is compiled into `src/osdmenu.c` for Type E. Since 2026-12-14 it uses the
proven `type-d-stock` in-image placement: the second boot-splash slot is the code cave and
`0x80345000` is scratch. The scratch *offsets* are the same as Type D:

| item | Type E |
|---|---|
| mod `.text` + `.rodata` | `0x80336F20` (13,408 B with the x4 default; ends `0x8033A380`; limit `0x8033A6C0`, 832 B spare) |
| scratch base | `0x80345000` |
| `ST` / `MENU` | base + `0x000` / `0x020` |
| `FPS_VAL` | base + `0x100` |
| stall/reel-end/OSD counters | base + `0x300` … `0x398` |
| persistent settings | stock `.401` settings struct `0x80E09F84` (words 5–17) |

The `.401` stubs therefore load `0x8034xxxx` with offsets `0x5100`/`0x533c`/`0x5338`, the same
`lui 0x8034` encoding Type D uses. The fps fallback is `0xD2F0` (18 fps, matching `FPS_DEFAULT`)
instead of `.401`'s stock `0xEA60` (20 fps); normal builds offer 16/18/24 fps. See
[`PLACEMENT.md`](PLACEMENT.md) for the dedupe, the cave limit and the scratch evidence.

## Still open

- **Current build verification.** The in-image placement and x4 fix have device results:
  the in-image runtime mod booted on a G3026, the stock UI/OSD/menu worked, x2 recordings completed
  (272 frames, then 400 after a restart, later a full 471 MB reel), and a full 2000+ frame reel ran
  at x4/16 after enlarging the bitstream window. The
  current FW 321 universal build passes the emulator matrix (all 24 tests, including the Type E rows)
  against `dumps/DUMP_401.BIN` (hooks applied in RAM, blob copied to `0x80336f20`, scratch at
  `0x80345000` cleared, no flash writes) but has not been re-run on a device. The standalone Type E
  build was not run through the emulator separately.
- **Flashable `.401` image.** The code placement is solved (the splash-dedupe slot at `0x80336f20`
  with scratch at `0x80345000`), but a flashable `FWDV280.BIN` is still not produced: Type E mod
  builds are emitted only as a card loader (`Flashable=no`) so the installed `.401` flash stays
  untouched. A flashable image needs device confirmation first; keeping Type E card-only may remain
  the safer choice.

Resolved and no longer open: runtime-loader support, the code-cave search, the first in-image
placement verification, and persistent settings (the stock `.401` settings struct at `0x80E09F84`
with the Type D word layout). The high-RAM arena (`0x87100000` / scratch `0x87140000`) was retired in
favor of the in-image splash-dedupe placement above.
