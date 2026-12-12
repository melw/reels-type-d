/* Type D stock (`.302` KAYG23) address map for src/osdmenu.c.
 *
 * Included with `-include` by build.py only for the type-d-stock target. The stock `.302` image is
 * the same firmware family as the videodoctor base, so every stock global (buttons, WB registers,
 * NVM settings struct, AE/encoder state) keeps the Type D defaults in osdmenu.c. Only the scratch
 * state moves: it lives in the first boot-splash slot, which is free because both splash selectors
 * now point at the combined splash in the Dnine cave.
 *
 * Scratch is not persistent: the slot is cleared at build time and `osd_main` clears it once more on
 * the first call (the slot is not part of the firmware's zeroed BSS). The NVM settings are the real
 * stock `.302` words.
 */
#ifndef KODAK_TYPE_D_STOCK_CFG_H
#define KODAK_TYPE_D_STOCK_CFG_H

#include <stdint.h>

/* Scratch in the freed first splash slot. Slot 1 is 0x37A0 bytes at 0x80333948; we use the first
 * 0x800 for the mod's state. Slot 2 holds the linked mod (see type_d_stock.py). */
#define TD_SCRATCH        0x80333948u

/* The slot is loaded from the image, not zeroed with BSS, so clear the block on the first osd_main
 * call. The build also clears the slot, but keep this for any reload that skips the image copy. */
#define SCRATCH_INIT      1

/* ---- scratch state (same offsets as the Type D defaults) ---------------------------------- */
#define ST                ((volatile uint32_t *)(TD_SCRATCH + 0x000u))
#define MENU              ((volatile uint32_t *)(TD_SCRATCH + 0x020u))
#define FPS_VAL_ADDR      (TD_SCRATCH + 0x100u)
#define BLK_ARMED         (TD_SCRATCH + 0x300u)
#define BLK_COUNT         (TD_SCRATCH + 0x304u)
#define BLK_DONE          (TD_SCRATCH + 0x308u)
#define QPMIN_ADDR        (TD_SCRATCH + 0x310u)
#define SZMAX_ADDR        (TD_SCRATCH + 0x328u)
#define CUMB_ADDR         (TD_SCRATCH + 0x32cu)
#define QPRAW_ADDR        (TD_SCRATCH + 0x330u)
#define SEED_ADDR         (TD_SCRATCH + 0x334u)
#define QPFLOOR_ADDR      (TD_SCRATCH + 0x338u)
#define BR_VAL_ADDR       (TD_SCRATCH + 0x33cu)
#define SENT_ADDR         (TD_SCRATCH + 0x340u)
#define CNT_T_ADDR        (TD_SCRATCH + 0x344u)
#define CNT_E_ADDR        (TD_SCRATCH + 0x348u)
#define GAPMAX_ADDR       (TD_SCRATCH + 0x34cu)
#define TICKS_ADDR        (TD_SCRATCH + 0x350u)
#define CNT_C_ADDR        (TD_SCRATCH + 0x354u)
#define ZREAPPLY          (TD_SCRATCH + 0x360u)
#define DG_CALLS          (TD_SCRATCH + 0x368u)
#define DG_CPT            (TD_SCRATCH + 0x36cu)
#define DG_HCUR           (TD_SCRATCH + 0x370u)
#define DG_HLAST          (TD_SCRATCH + 0x374u)
#define KCB_ORIG          (TD_SCRATCH + 0x378u)
#define KQ                ((volatile uint32_t *)(TD_SCRATCH + 0x380u))

/* Inline-asm fragments that name the scratch addresses. The Type D defaults encode 0x8034xxxx;
 * these encode the freed-slot base 0x80333xxx. The return addresses are unchanged (same stock code). */
#define FPS_LOAD_ASM      "  lui   $7, 0x8033\n  lw    $7, 0x3a48($7)\n"
#define BR_LOAD_ASM       "  lui   $1, 0x8033\n  lw    $1, 0x3c84($1)\n"
#define QP_LOAD_ASM       "  lui   $3, 0x8033\n  lw    $3, 0x3c80($3)\n"

/* NVM_* are deliberately NOT overridden: the stock `.302` settings struct is present and
 * persistent, so WB/date/fps/bitrate/Qp/exposure settings survive a power-cycle like Type D. */

#endif /* KODAK_TYPE_D_STOCK_CFG_H */
