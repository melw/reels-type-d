/* Type D stock (`.302` KAYG23) address map for src/osdmenu.c.
 *
 * Included with `-include` by build.py only for the type-d-stock target. The stock `.302` image is
 * the same firmware family as the videodoctor base, so every stock global (buttons, WB registers,
 * NVM settings struct, AE/encoder state) keeps the Type D defaults in osdmenu.c. Scratch uses the
 * same in-image block the videodoctor base uses (`0x80345000`), which sits inside the unused Dnine
 * calibration region. It is in the cached image area; the earlier high-RAM block (`0x87140000`) was
 * device-confirmed as the cause of the post-splash delay.
 *
 * Scratch is not persistent: the build zeroes the block and `osd_main` clears it again on the first
 * call (SCRATCH_INIT) because it is image data, not the firmware's zeroed BSS. The NVM settings are
 * the real stock `.302` words.
 */
#ifndef KODAK_TYPE_D_STOCK_CFG_H
#define KODAK_TYPE_D_STOCK_CFG_H

#include <stdint.h>

/* In-image scratch block, the Type D default address. `type_d_stock.py` zeroes 0x800 bytes here in
 * the image and the loader patches the installed flash image to match. The stock bytes at this
 * address are part of the Dnine calibration JPEG, which normal boot never decodes. */
#define TD_SCRATCH        0x80345000u

/* Clear the block on the first osd_main call as well; it is image data, not zeroed BSS. */
#define SCRATCH_INIT      1

/* Runtime features enabled for this target:
 *  - RES_SEL: menu/NVM resolution switch (1600x1200 / 1728x1296). Only the encode-mode table is
 *    switched; the stock geometry getter stays in place at both sizes. (The vd crop clamp tried in
 *    builds 11-13 was removed: it corrupted the stock 1600 preview, while build 15's clamp bypass
 *    gave a clean preview.)
 *  - FPS_20: add 20 fps to the FPS cycle (the stock `.302` default). */
#define RES_SEL           1
#define FPS_20            1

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
 * these encode the in-image base. The return addresses are unchanged (same stock code). */
#define FPS_LOAD_ASM      "  lui   $7, 0x8034\n  lw    $7, 0x5100($7)\n"
#define BR_LOAD_ASM       "  lui   $1, 0x8034\n  lw    $1, 0x533c($1)\n"
#define QP_LOAD_ASM       "  lui   $3, 0x8034\n  lw    $3, 0x5338($3)\n"

/* NVM_* are deliberately NOT overridden: the stock `.302` settings struct is present and
 * persistent, so WB/date/fps/bitrate/Qp/exposure settings survive a power-cycle like Type D. */

#endif /* KODAK_TYPE_D_STOCK_CFG_H */
