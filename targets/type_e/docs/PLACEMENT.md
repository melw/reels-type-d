# Type E `.401` placement notes

Status: **blocked on finding a safe code cave in the loaded `.401` image.** The splash-only image works and
is the current Type E test path. This note records what the `.401` layout actually looks like so the next
attempt does not repeat the Type D assumption.

Base: `targets/type_e/base/stock-401.rbn`, 14,712,716 B (`0xE07F8C`), SHA256 `09c64ddc…d5ed76`.

## Why the Type D address cannot be reused

Type D links at `0x8034116c`, into a 56,356-byte (`0xDC24`, `0x34116c-0x34ED90`) hole in the D image.

In `.401` that whole range is **dense**. The space was taken by resources that `.401` added:

| `.401` offset | what |
|---|---|
| `0x33A6C0` | JPEG, SOF 160×88, EOI `0x33BBF4` (a second/extra start-up or UI image) |
| `0x33C46C` | JPEG, SOF 160×89, EOI `0x33D9FC` |
| `0x33D9FC-0x357C70` | ~107 KB of non-JPEG resource data (font/bitmap/palette-like) |
| `0x357C70` | extent/size table, entries in `0x9DA`-byte blocks |
| `0x357E08` | first block of that table: `6A 00 BE` then zeros to `0x3587E2` |

The 2,519-byte zero run at `0x357E0B` looks like a gap but is **exactly one `0x9DA` block of the table at
`0x357C70`** (`0x357E08 + 0x9DA = 0x3587E2`). It is a resource/data block, not free RAM.

## The large zero runs are buffers or image data

The biggest all-zero runs in `.401` are:

| offset | length | note |
|---|---:|---|
| `0xC98593` | 10,152 B (`0x27A8`) | surrounded by `D6/E3/EA/16` palette-like pixels |
| `0x8B679C` | 9,835 B (`0x266B`) | same |
| `0x76E9CA` | 8,702 B (`0x21FE`) | same |
| `0xC8E610` | 8,466 B (`0x2112`) | same |
| `0x9CB2AC` | 7,886 B (`0x1ECE`) | same |
| `0xCA7B68` | 7,728 B (`0x1E30`) | same |

Those byte patterns are black regions inside decoded UI/asset bitmaps, not linker holes. The tail of the image
also contains a memory-pool descriptor table at `0xE07E80` listing buffers of `0x1F40` … `0x17700` bytes with
pointers around `0x80DD9xxx`; the matching zero ranges are runtime buffers.

**Result:** no all-zero run in `.401` is large enough for the current mod (`.text` 11,396 B + `.rodata`
1,952 B = 13,396 B in the Type D build), and the largest one is not free anyway.

## Options

1. **Runtime placement through the card loader (recommended first test).**
   The patch-loader already relocates itself to `0x87000000`, with the stack at `0x87E00000`; the camera has
   128 MB of RAM and the `.401` image only occupies the low ~14 MB. The loader can copy the mod to a high-RAM
   arena (e.g. `0x87100000`, scratch `0x87140000`), patch the `.401` hook sites in RAM, and start the
   installed firmware. No permanent image space is needed and the installed firmware is untouched.

2. **Reclaim a `.401` resource.** Remove or relocate an unused `.401`-only asset block to free 11–14 KB. This
   needs runtime tests to prove the asset is unused, so it is a later option.

3. **Split the mod across several caves.** The build/splice layer can place `.text` and `.rodata` separately,
   but we still need *proven* caves; the current scan found none.

4. **Shrink the mod.** Not realistic for the full OSD/menu/exposure feature set; only a tiny "hello OSD" stub
   might fit in a small resource block.

## Recommended next step

Do option 1 first: build a **runtime-placement Type E test** (mod linked at `0x87100000`, loaded and hooked by
`FW96658T.BIN`). Keep the current splash-only full-image path for the boot/asset test. Only look at option 2
if the runtime path proves the `.401` addresses and hooks, and a permanent flash image is then wanted.

## Update 2026-12-11: address map finished, arena chosen

The Type D → `.401` address mapping is now complete enough to compile the full mod: see
[`ADDRESSES.md`](ADDRESSES.md). `targets/type_e_cfg.h` links the mod at `0x87100000` with scratch at
`0x87140000`. The hook table was validated against the stock `.401` image (all expected words match).

What remains before a device test:

1. **Arena safety.** Prove the firmware does not use `0x87100000` after boot. The `.401` image ends around
   `0x80E10000`, but the heap could still be placed high. A small loader probe that writes/reads a marker
   after the UI is up would settle it.
2. ~~Runtime loader support.~~ Done: `pldr.c` copies the blob to `RUNTIME_LOAD`, zeroes `SCRATCH_BASE`
   and starts the installed firmware with the hook sites patched in RAM.
3. **Settings.** The first test uses a scratch "NVM" block, so settings do not survive a power-cycle. The
   real `.401` struct maps to `0x80E09F84`; which words are free there still needs proof.

## Update 2026-12-11: runtime build working, emulator-clean

`python3 build.py --target type-e --build 2 --card` now builds the complete mod for the runtime arena:

- linked at `0x87100000`, 13,200 B, scratch `0x87140000` (`0x800` B);
- the card loader copies the blob to `0x87100000`, zeroes the scratch block, patches the hook sites in
  RAM and starts the installed firmware;
- the build stages `FW96658T.BIN` and a `vd-osd-hooks.bcl` for inspection, and marks the manifest
  `Flashable=no`; no `FWDV280.BIN` is produced;
- `tools/emu_pldr.py` passes all six cases against `dumps/DUMP_401.BIN`, including the check that the
  blob lands at `0x87100000` before handoff.

The remaining risk is the device, not the build: if `.401` later reuses `0x87100000` for its own heap or
display buffers, the mod will be overwritten. Test the card loader on the G3026 and watch for corruption
or a reset; a high-RAM marker probe is the next diagnostic if it fails.

