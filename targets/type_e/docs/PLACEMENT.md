# Type E `.401` placement notes

The mod links into the 14,240 B second boot-splash slot at `0x80336F20`, freed by
the same 2-byte splash-selector dedupe as `type-d-stock`, and uses the cached in-image block
`0x80345000` as scratch. The installed flash is never modified: the card loader supplies the blob at
boot.

Base: `targets/type_e/base/stock-401.rbn`, 14,712,716 B (`0xE07F8C`), SHA256 `09c64ddc…d5ed76`.

## Layout

| item | address | bytes |
|---|---|---:|
| mod `.text` + `.rodata` | `0x80336F20` … `0x8033A380` | 13,408 (x4 default) |
| placement limit (Dnine notice) | `0x8033A6C0` | 832 B headroom |
| scratch base | `0x80345000` … `0x80345800` | 2,048 |
| card loader / stack / stage 1 | `0x87000000` / `0x87E00000` / `0x87F00000` | unchanged |

The default is x4; `targets/type_e.py` patches the SMR ring sizing (`0x1ac0a4`/`0x1ac550`) so x4
runs without stalling; settings persist in the stock `.401` settings struct; see
[ADDRESSES.md](ADDRESSES.md).

## Why the Type D cave cannot be reused

Type D links at `0x8034116C`, into a 56,356 B (`0xDC24`, `0x34116C`–`0x34ED90`) hole in the D image.
That whole range is dense in `.401`: it contains two extra start-up/UI JPEGs, roughly 107 KB of
font/bitmap/palette-like resource data, and an extent table with `0x9DA`-byte blocks. The zero runs
that look like gaps are blocks inside that table, not free space.

The largest all-zero runs in `.401` are only 7.7–10.2 KB, and they are black regions inside decoded
UI/bitmap data or runtime buffers. The tail also contains a memory-pool descriptor table at
`0xE07E80` listing buffers of `0x1F40`–`0x17700` bytes. None of these is a usable code cave for the
13 KB mod.

## Boot-splash dedupe

The `.401` boot splash is stored twice, byte for byte, at `0x333780` and `0x336F20` (14,240 B each).
The only reference into slot 2 is the selector at `0x108B80`:

```
80108b78  lui   v0,0x8033
80108b7c  ...
80108b80  addiu v0,v0,0x6f20     ; slot 2; patched to addiu v0,v0,0x3780 (slot 1)
```

The `s0 == 0` branch already returns slot 1 (`0x108BC4`/`0x108BC8`). The 2-byte dedupe frees
`0x336F20`–`0x33A6BF`, which ends exactly at the Dnine notice JPEG. Both splash size getters already
return `0x37A0` (`li v0,0x37a0` at `0x125D10` and `0x125D30`), so the dedupe needs no getter change.

A mod build writes the info splash into slot 1 only and clears slot 2. `--no-mod` writes both slots.

## Scratch block

`0x80345000`–`0x803457FF` lies inside the hidden Dnine notice JPEG (`0x33A6C0` + 120,240 B), the same
block `type-d-stock` build 10 uses and which is device-confirmed fast and clean. Evidence that normal
operation does not touch it:

- no 32-bit literal `0x80345000` anywhere in the image;
- the only `lui 0x8034` in the image is the notice loader at `0x108C8C`
  (`lui a1,0x8034; addiu a1,a1,-0x5940` → `0x8033A6C0`), called from the hidden `UIFlowWndCalib`
  key sequence; there is no `lui 0x8034` + offset into the `0x5000` scratch range;
- the notice is not the boot splash, and normal boot never decodes it.

The block is zeroed in the target image and again by `load_mod()` at boot, so an uninitialised
scratch (for example the OnTimer path running before the first `osd_main`) sees zeros. It holds only
runtime state; persistent settings live in the stock `.401` settings struct at `0x80E09F84`.

## Runtime-only card loader

The card loader decompresses the installed `.401` to RAM, applies the dedupe, hook and
quality/resolution patches, clears the cave and scratch, copies the blob to `0x80336F20`, and starts
the firmware. The installed flash is never written. The build stages `vd-osd-hooks.bcl` with
`Flashable=no`, not a `FWDV280.BIN`.

## Cache safety

`load_mod()` uses cached stores. The own path then runs `cache_all()` (16 KB writeback+invalidate and
I-invalidate, the same loop bounds the stage-1 helpers use), and the Type D bootloader path uses its
`dflush`/`iinval`. The earlier high-RAM blob used the same path and ran on a G3026, so this is not a
new mechanism.

## Verification

- The in-image runtime build booted on a G3026: the stock UI/OSD/menu worked, x2 recordings
  completed (272 frames, then 400 after a restart; later a full 471 MB reel), and a full 2000+
  frame reel at x4/16 ran cleanly after enlarging the H.264 bitstream window by 2 MiB.
- The FW 321 universal build (which includes the Type E rows) passes the emulator matrix (all 24
  tests). The standalone Type E build was not run separately, and neither has been re-run on a device
  yet.
- Settings persistence is resolved; a flashable `.401` image remains open. See [ADDRESSES.md](ADDRESSES.md).
