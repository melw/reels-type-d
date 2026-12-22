/* Type E (`.401` G3026) address map for src/osdmenu.c.
 *
 * Included with `-include` by build.py only for the Type E target. Every value here was derived
 * from the `.401` image by instruction-shape/function alignment against Type D, then checked
 * against the stock words at the hook sites (see targets/type_e/docs/ADDRESSES.md).
 *
 * Layout: like type-d-stock, the mod links into the second boot-splash slot (`0x80336f20`, freed by
 * the splash-selector dedupe) and the scratch state lives in the cached in-image block
 * `0x80345000` (inside the hidden Dnine notice, which normal boot never decodes). The card loader
 * copies the blob there at boot, so the installed flash image is untouched. Persistent settings use
 * the stock `.401` settings struct (`0x80E09F84`, the Type D struct shifted by -0xE20).
 */
#ifndef KODAK_TYPE_E_CFG_H
#define KODAK_TYPE_E_CFG_H

#include <stdint.h>

/* ---- runtime layout (card-loader test) ---------------------------------------------------- */
#define TE_CODE_BASE   0x80336F20u   /* mod .text/.rodata: splash slot 2, copied in by the loader */
#define TE_SCRATCH     0x80345000u   /* cached in-image scratch (Dnine notice) */

/* Scratch is image data, not the firmware's zeroed BSS: clear it on the first osd_main call. */
#define SCRATCH_INIT   1

/* ---- stock globals (`.401`) --------------------------------------------------------------- */
#define BTN_CODE          0xA0E8A9B0u
#define BTN_HOLD          0xA0E8A9BCu

#define WB_R              0x80F8F93Cu
#define WB_G              0x80F8F940u
#define WB_B              0x80F8F944u
#define WB_R2             0x80F8F948u
#define WB_G2             0x80F8F94Cu
#define WB_B2             0x80F8F950u

#define AE_FLAGS          0x80F8163Cu
#define AE_CUR_EXP        0x80F81764u
#define AE_MODE           0x80F8176Cu
#define AE_GAIN_ADDR      0x80F81778u
#define EXP_ADDR          0x80F81774u

#define RES_W_ADDR        0x80DDB8F0u
#define RES_H_ADDR        0x80DDB8F4u
#define CTX_ADDR          0x80E966BCu
#define MOVIE_STATE_ADDR  0x80E09804u
#define DISP_HANDLE_ADDR  0x80E07FD0u

#define FA_TYPE           0x80E09104u
#define FA_PARAMS         0x80E0911Cu
#define KEY_CB            0x80E8A9C0u

#define SETDATE_ADDR      0x80069EA0u
#define FULL_STOP_ADDR    0x801203BCu
#define MOTOR_STOP_ADDR   0x80DDB848u

/* SMR/encoder diagnostic globals (.401). The .302 defaults in osdmenu.c are +0xE20
 * (the SMedia BSS is the same layout shifted by 0xE20 between .302 and .401). */
#define SMR_VIDTRIG       0x80E3EA00u
#define SMR_RING          0x80E3DF18u
#define SMR_X_ADDR        0x80E3E49Cu
#define SMR_TASK_BYTES    0x80E3E4B0u
#define SMR_STOP_ADDR     0x80DF0E50u
#define SMR_E6F8          0x80E3E6F8u
#define SMR_FREE0         0x80E3E4D0u
#define SMR_FREE4         0x80E3E4D4u
#define SMR_QADD          0x80E3CAACu
#define SMR_QSTATE        0x80E3E500u
#define SMR_QMOD          0x80DF0FA4u

/* ---- scratch state (same offsets as Type D, based at TE_SCRATCH) -------------------------- */
#define ST                ((volatile uint32_t *)(TE_SCRATCH + 0x000u))
#define MENU              ((volatile uint32_t *)(TE_SCRATCH + 0x020u))
#define FPS_VAL_ADDR      (TE_SCRATCH + 0x100u)
#define BLK_ARMED         (TE_SCRATCH + 0x300u)
#define BLK_COUNT         (TE_SCRATCH + 0x304u)
#define BLK_DONE          (TE_SCRATCH + 0x308u)
#define QPMIN_ADDR        (TE_SCRATCH + 0x310u)
#define SZMAX_ADDR        (TE_SCRATCH + 0x328u)
#define CUMB_ADDR         (TE_SCRATCH + 0x32cu)
#define QPRAW_ADDR        (TE_SCRATCH + 0x330u)
#define SEED_ADDR         (TE_SCRATCH + 0x334u)
#define QPFLOOR_ADDR      (TE_SCRATCH + 0x338u)
#define BR_VAL_ADDR       (TE_SCRATCH + 0x33cu)
#define SENT_ADDR         (TE_SCRATCH + 0x340u)
#define CNT_T_ADDR        (TE_SCRATCH + 0x344u)
#define CNT_E_ADDR        (TE_SCRATCH + 0x348u)
#define GAPMAX_ADDR       (TE_SCRATCH + 0x34cu)
#define TICKS_ADDR        (TE_SCRATCH + 0x350u)
#define CNT_C_ADDR        (TE_SCRATCH + 0x354u)
#define ZREAPPLY          (TE_SCRATCH + 0x360u)
#define DG_CALLS          (TE_SCRATCH + 0x368u)
#define DG_CPT            (TE_SCRATCH + 0x36cu)
#define DG_HCUR           (TE_SCRATCH + 0x370u)
#define DG_HLAST          (TE_SCRATCH + 0x374u)
#define KCB_ORIG          (TE_SCRATCH + 0x378u)
#define KQ                ((volatile uint32_t *)(TE_SCRATCH + 0x380u))

/* Persistent settings: the stock `.401` settings struct at 0x80E09F84 (Type D 0x80E0ADA4
 * shifted by -0xE20). Stock uses words 0-4; these words are free and range-checked on load, so a
 * fresh unit (all zero) falls back to the defaults and settings survive a power-cycle. */
#define NVM_R             0x80E09F98u   /* word 5 */
#define NVM_G             0x80E09F9Cu   /* word 6 */
#define NVM_B             0x80E09FA0u   /* word 7 */
#define NVM_YEAR          0x80E09FA4u   /* word 8 */
#define NVM_MON           0x80E09FA8u   /* word 9 */
#define NVM_DAY           0x80E09FACu   /* word 10 */
#define NVM_FPSN          0x80E09FB0u   /* word 11 = fps number (16, 18 or 24) */
#define NVM_AST           0x80E09FB8u   /* word 13 = reel-end auto-stop disable flag */
#define NVM_BR            0x80E09FBCu   /* word 14 = bitrate multiplier (1/2/4) */
#define NVM_QPF           0x80E09FC0u   /* word 15 = Qp floor (0 = off, 15..22) */
#define NVM_AEXP          0x80E09FC4u   /* word 16 = manual exposure (us); 0/out of range = Auto */
#define NVM_AGAIN         0x80E09FC8u   /* word 17 = gain held in manual (x100) */

/* ---- inline-asm fragments ---------------------------------------------------------------- */
/* These are the `.401` equivalents of the Type D stubs. The bitrate/Qp return addresses are the
 * instruction two words after the mapped hook site; the OnTimer trampoline reproduces `.401`'s
 * `addiu sp,-0xf8` + delay-slot `move a3,a2` and resumes at 0x8011e364. The scratch loads use the
 * same `lui 0x8034` base as Type D: 0x80345000 + the scratch offsets. */
#define FPS_LOAD_ASM      "  lui   $7, 0x8034\n  lw    $7, 0x5100($7)\n"
#define FPS_DEF_ASM       "0xd2f0"      /* stub fallback = 18 fps, matching FPS_DEFAULT (was stock 0xea60/20) */
#define BR_LOAD_ASM       "  lui   $1, 0x8034\n  lw    $1, 0x533c($1)\n"
#define BR_RET_ASM        "0x802405fc"
#define QP_LOAD_ASM       "  lui   $3, 0x8034\n  lw    $3, 0x5338($3)\n"
#define QP_RET_ASM        "0x802410e8"
#define COMPOSE_LOAD_ASM  "  lui   $t9,0x8010\n  ori   $t9,$t9,0xc184\n"
#define ONTIMER_FRAME_ASM "0xF8"
#define ONTIMER_PRE_ASM   "  move  $7, $6\n"
#define ONTIMER_RET_ASM   "0x8011e364"

#endif /* KODAK_TYPE_E_CFG_H */
