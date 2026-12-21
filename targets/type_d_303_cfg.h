/* Type D .303 (A3026 KAZJ15) address map for src/osdmenu.c.
 *
 * Included with `-include` by build.py only for the type-d-303 target. Every data/BSS global
 * shifts by -0x70 relative to `.302`. The mod links into the second boot-splash slot
 * (`0x803370B4`, freed by the splash-selector dedupe) and scratch uses the cached in-image block
 * `0x80345000` (inside the unused Dnine region), matching type-d-stock.
 */
#ifndef KODAK_TYPE_D_303_CFG_H
#define KODAK_TYPE_D_303_CFG_H

#include <stdint.h>

#define TD_SCRATCH        0x80345000u
#define SCRATCH_INIT      1
#define RES_SEL           1
#define FPS_20            1

/* ---- stock globals (`.303`, -0x70 from `.302`) ------------------------------------------ */
#define BTN_CODE          0xA0E8B760u
#define BTN_HOLD          0xA0E8B76Cu
#define KEY_CB            0x80E8B770u

#define WB_R              0x80F906ECu
#define WB_G              0x80F906F0u
#define WB_B              0x80F906F4u
#define WB_R2             0x80F906F8u
#define WB_G2             0x80F906FCu
#define WB_B2             0x80F90700u

#define AE_FLAGS          0x80F823ECu
#define AE_CUR_EXP        0x80F82514u
#define AE_MODE           0x80F8251Cu
#define EXP_ADDR          0x80F82524u
#define AE_GAIN_ADDR      0x80F82528u

#define RES_W_ADDR        0x80DDC6A8u
#define RES_H_ADDR        0x80DDC6ACu
#define CTX_ADDR          0x80E9746Cu
#define MOVIE_STATE_ADDR  0x80E0A5B4u
#define DISP_HANDLE_ADDR  0x80E08D80u

#define FA_TYPE           0x80E09EB4u
#define FA_PARAMS         0x80E09ECCu

#define SETDATE_ADDR      0x80069EA0u
#define FULL_STOP_ADDR    0x801203A4u
#define MOTOR_STOP_ADDR   0x80DDC600u

/* NVM persistent settings struct (0x80E0AD34, -0x70 from `.302`). */
#define NVM_RES           0x80E0AD40u
#define NVM_R             0x80E0AD48u
#define NVM_G             0x80E0AD4Cu
#define NVM_B             0x80E0AD50u
#define NVM_YEAR          0x80E0AD54u
#define NVM_MON           0x80E0AD58u
#define NVM_DAY           0x80E0AD5Cu
#define NVM_FPSN          0x80E0AD60u
#define NVM_AST           0x80E0AD68u
#define NVM_BR            0x80E0AD6Cu
#define NVM_QPF           0x80E0AD70u
#define NVM_AEXP          0x80E0AD74u
#define NVM_AGAIN         0x80E0AD78u

/* SMR/encoder diagnostic globals (-0x70 from `.302`). */
#define SMR_VIDTRIG       0x80E3F7B0u
#define SMR_RING          0x80E3ECC8u
#define SMR_X_ADDR        0x80E3F24Cu
#define SMR_TASK_BYTES    0x80E3F260u
#define SMR_STOP_ADDR     0x80DF1C00u
#define SMR_E6F8          0x80E3F4A8u
#define SMR_FREE0         0x80E3F280u
#define SMR_FREE4         0x80E3F284u
#define SMR_QADD          0x80E3D85Cu
#define SMR_QSTATE        0x80E3F2B0u
#define SMR_QMOD          0x80DF1D54u

/* ---- scratch state (based at TD_SCRATCH) ------------------------------------------------- */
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

/* ---- inline-asm fragments ---------------------------------------------------------------- */
#define FPS_LOAD_ASM      "  lui   $7, 0x8034\n  lw    $7, 0x5100($7)\n"
#define FPS_DEF_ASM       "0xea60"
#define BR_LOAD_ASM       "  lui   $1, 0x8034\n  lw    $1, 0x533c($1)\n"
#define BR_RET_ASM        "0x80240594"
#define QP_LOAD_ASM       "  lui   $3, 0x8034\n  lw    $3, 0x5338($3)\n"
#define QP_RET_ASM        "0x80241080"
#define COMPOSE_LOAD_ASM  "  lui   $t9,0x8010\n  ori   $t9,$t9,0xc164\n"
#define ONTIMER_FRAME_ASM "0xF8"
#define ONTIMER_PRE_ASM   "  move  $7, $6\n"
#define ONTIMER_RET_ASM   "0x8011e34c"

#define RES_STATE_HI_ASM  "0x80e1"
#define RES_STATE_LO_ASM  "-0x5a4c"
#define RES_NVM_LO_ASM    "-0x52c0"
#define RES_TBL_HI_ASM    "0x80de"
#define RES_W_LO_ASM      "-0x3958"
#define RES_H_LO_ASM      "-0x3954"

#endif /* KODAK_TYPE_D_303_CFG_H */
