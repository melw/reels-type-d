/* Type D .304 (D0926 KAZM28) address map for src/osdmenu.c.
 *
 * Included with `-include` by build.py only for the type-d-304 target. Every data/BSS global
 * shifts by -0x180 relative to `.302`. The mod links into the second boot-splash slot
 * (`0x80336FD8`, freed by the splash-selector dedupe) and scratch uses the cached in-image block
 * `0x80345000` (inside the unused Dnine region), matching type-d-stock.
 */
#ifndef KODAK_TYPE_D_304_CFG_H
#define KODAK_TYPE_D_304_CFG_H

#include <stdint.h>

#define TD_SCRATCH        0x80345000u
#define SCRATCH_INIT      1
#define RES_SEL           1
#define FPS_20            1

/* ---- stock globals (`.304`, -0x180 from `.302`) ----------------------------------------- */
#define BTN_CODE          0xA0E8B650u
#define BTN_HOLD          0xA0E8B65Cu
#define KEY_CB            0x80E8B660u

#define WB_R              0x80F905DCu
#define WB_G              0x80F905E0u
#define WB_B              0x80F905E4u
#define WB_R2             0x80F905E8u
#define WB_G2             0x80F905ECu
#define WB_B2             0x80F905F0u

#define AE_FLAGS          0x80F822DCu
#define AE_CUR_EXP        0x80F82404u
#define AE_MODE           0x80F8240Cu
#define EXP_ADDR          0x80F82414u
#define AE_GAIN_ADDR      0x80F82418u

#define RES_W_ADDR        0x80DDC598u
#define RES_H_ADDR        0x80DDC59Cu
#define CTX_ADDR          0x80E9735Cu
#define MOVIE_STATE_ADDR  0x80E0A4A4u
#define DISP_HANDLE_ADDR  0x80E08C70u

#define FA_TYPE           0x80E09DA4u
#define FA_PARAMS         0x80E09DBCu

#define SETDATE_ADDR      0x80069EA0u
#define FULL_STOP_ADDR    0x801203A0u
#define MOTOR_STOP_ADDR   0x80DDC4F0u

/* NVM persistent settings struct (0x80E0AC24, -0x180 from `.302`). */
#define NVM_RES           0x80E0AC30u
#define NVM_R             0x80E0AC38u
#define NVM_G             0x80E0AC3Cu
#define NVM_B             0x80E0AC40u
#define NVM_YEAR          0x80E0AC44u
#define NVM_MON           0x80E0AC48u
#define NVM_DAY           0x80E0AC4Cu
#define NVM_FPSN          0x80E0AC50u
#define NVM_AST           0x80E0AC58u
#define NVM_BR            0x80E0AC5Cu
#define NVM_QPF           0x80E0AC60u
#define NVM_AEXP          0x80E0AC64u
#define NVM_AGAIN         0x80E0AC68u

/* SMR/encoder diagnostic globals (-0x180 from `.302`). */
#define SMR_VIDTRIG       0x80E3F6A0u
#define SMR_RING          0x80E3EBB8u
#define SMR_X_ADDR        0x80E3F13Cu
#define SMR_TASK_BYTES    0x80E3F150u
#define SMR_STOP_ADDR     0x80DF1AF0u
#define SMR_E6F8          0x80E3F398u
#define SMR_FREE0         0x80E3F170u
#define SMR_FREE4         0x80E3F174u
#define SMR_QADD          0x80E3D74Cu
#define SMR_QSTATE        0x80E3F1A0u
#define SMR_QMOD          0x80DF1C44u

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
#define BR_RET_ASM        "0x802405e0"
#define QP_LOAD_ASM       "  lui   $3, 0x8034\n  lw    $3, 0x5338($3)\n"
#define QP_RET_ASM        "0x802410cc"
#define COMPOSE_LOAD_ASM  "  lui   $t9,0x8010\n  ori   $t9,$t9,0xc164\n"
#define ONTIMER_RET_ASM   "0x8011e34c"

#define RES_STATE_HI_ASM  "0x80e1"
#define RES_STATE_LO_ASM  "-0x5b5c"
#define RES_NVM_LO_ASM    "-0x53d0"
#define RES_TBL_HI_ASM    "0x80de"
#define RES_W_LO_ASM      "-0x3a68"
#define RES_H_LO_ASM      "-0x3a64"

#endif /* KODAK_TYPE_D_304_CFG_H */
