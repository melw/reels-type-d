/* osdmenu.c -- Kodak Reels Type D firmware mod (on-screen display, settings menu, recording guards).
 *
 * Linked at 0x8034116c and spliced into videodoctor's Type D base by tools/osd_build.py, which also
 * installs the hooks that call into this file (see docs/TECHNICAL.md for the full map):
 *   osd_main      per captured frame (via the stock WB call): draw OSD, run the menu, apply WB/FPS/date
 *   fps_stub      frame-rate setup: 16, 18 or 24 fps from the menu
 *   bitrate_stub  record-init: bitrate multiplier x1/x2/x4 from the menu
 *   qpfloor_stub  rate-control minimum Qp (menu "QpF", OFF = stock behaviour)
 *   my_ontimer    movie-window timer (~2-3 Hz): stall detector, REC STALLED warning, reel-end auto-stop
 *   wrap_compose  UI compose blit: repaint the OSD when the blit wipes it (fixes the record-mode flicker)
 *   ae_exp_hook / ae_gain_hook   the AE's sensor exposure/gain calls: substitute the manual values
 *
 * Buttons: D button struct @ 0xA0E8b7d0 (uncached):
 *   button[0]@0xA0E8b7d0 = code bitmask: UP 0x1 DOWN 0x2 LEFT 0x4 RIGHT 0x8 BACK 0x20
 *                          NEG/- 0x100 PLUS/+ 0x200 OK 0x800
 *   button[3]@0xA0E8b7dc = hold counter (ramps to 0x40 while held; 0 on release)
 *
 * DESIGN: we are a PASSIVE reader of the button struct -- we cannot suppress the stock UI's own
 * handling. So the menu only acts DURING RECORDING, where the stock UI leaves the direction/+/- buttons
 * free (0dan0's A/B/C approach). OK (Stop) and BACK are left untouched.
 *
 * Menu: Up/Down = move between rows (the edited value is shown in [brackets]); +/- = fine adjust;
 * Left/Right = coarse adjust (WB +/-16, year +/-10). Settings persist in free NVM words (see NVM_*).
 *
 * Many comments below keep the history of how a value was found or why an approach was dropped. Build
 * numbers refer to the development log in docs/CHANGELOG.md.
 */
#include <stdint.h>
#include "font_data.h"

extern int orig(void *a0, void *a1, void *a2, void *a3);   /* 0x802b7b7c WB */
extern uint32_t resolve(uint32_t h);                       /* 0x80006500 */

#define YEL 1
#define CYN 4
#define QPC 5
#define WHT 255
#define RED 3
#define SH  480

/* ---- optional runtime features (a target config header overrides) ------------------------- */
#ifndef RES_SEL
#define RES_SEL 0          /* 1 = menu/NVM resolution switch (1600x1200 / 1728x1296) */
#endif
#ifndef FPS_20
#define FPS_20 0           /* 1 = include 20 fps in the FPS cycle */
#endif

/* ---- per-target address map ---------------------------------------------------------------
 * Everything below that differs between firmware families is guarded by #ifndef: the Type D
 * values are the defaults, and a target config header (passed with -include) overrides them.
 * Keeping the defaults here means the Type D build compiles exactly as it did before. */

/* D button struct (uncached) */
#ifndef BTN_CODE
#define BTN_CODE 0xA0E8b7d0u
#endif
#ifndef BTN_HOLD
#define BTN_HOLD 0xA0E8b7dcu
#endif

/* WB gain registers (+ shadow copy) */
#ifndef WB_R
#define WB_R 0x80F9075Cu
#endif
#ifndef WB_G
#define WB_G 0x80F90760u
#endif
#ifndef WB_B
#define WB_B 0x80F90764u
#endif
#ifndef WB_R2
#define WB_R2 0x80F90768u
#endif
#ifndef WB_G2
#define WB_G2 0x80F9076Cu
#endif
#ifndef WB_B2
#define WB_B2 0x80F90770u
#endif

/* NVM persistent settings struct 0x80E0ADA4: stock uses words 0(EV)/1(Sharp)/2(Tint)/4(flag);
 * words 5,6,7 read 0 + never change with any stock setting -> FREE. Store WB R/G/B there.
 * (0,0,0) = "not set" -> don't auto-apply (valid gains are always > 0). */
#ifndef NVM_R
#define NVM_R 0x80E0ADB8u   /* word 5 */
#endif
#ifndef NVM_G
#define NVM_G 0x80E0ADBCu   /* word 6 */
#endif
#ifndef NVM_B
#define NVM_B 0x80E0ADC0u   /* word 7 */
#endif
#ifndef NVM_YEAR
#define NVM_YEAR 0x80E0ADC4u /* word 8 */
#endif
#ifndef NVM_MON
#define NVM_MON  0x80E0ADC8u /* word 9 */
#endif
#ifndef NVM_DAY
#define NVM_DAY  0x80E0ADCCu /* word 10 */
#endif
#ifndef NVM_FPSN
#define NVM_FPSN 0x80E0ADD0u /* word 11 = fps number (16, 18 or 24) */
#endif
#ifndef NVM_QPF
#define NVM_QPF  0x80E0ADE0u /* word 15 = Qp floor, NEW semantics: 0 = OFF, else 15..22. */
#endif
#ifndef NVM_BR
#define NVM_BR   0x80E0ADDCu /* word 14 = bitrate multiplier, ONLY 1/2/4 (0/unset/anything else -> BR_DEF). */
#endif
#ifndef NVM_AEXP
#define NVM_AEXP  0x80E0ADE4u /* word 16 = manual exposure (us); 0/out of range = Auto (fresh unit reads 0) */
#endif
#ifndef NVM_AGAIN
#define NVM_AGAIN 0x80E0ADE8u /* word 17 = gain captured when manual was entered (x100) */
#endif
#ifndef NVM_AST
#define NVM_AST  0x80E0ADD8u /* word 13 = reel-end auto-stop. Stored as a DISABLE flag so a fresh unit
                              * (NVM reads 0) defaults to ON: 0/unset = ON, 1 = user turned it OFF. */
#endif
#if RES_SEL
/* word 3 (0x80E0ADB0) is stock-unused and reads 0. The stock boot validator (0x801260bc) clamps it
 * to < 3 (any value >= 3 is zeroed), so store 1 = std (1600x1200), 2 = native (1728x1296), 0 = default. */
#ifndef NVM_RES
#define NVM_RES  0x80E0ADB0u /* word 3 = resolution (0 = default, 1 = std 1600, 2 = native 1728) */
#endif
#ifndef RES_DEF_WIDTH
#define RES_DEF_WIDTH 1728   /* overridden by build.py from --resolution */
#endif
#define RES_STD_W     1600u
#define RES_STD_H     1200u
#define RES_NATIVE_W  1728u
#define RES_NATIVE_H  1296u
#endif

/* scratch state (reset every power-cycle):
 *   ST   @0x80345000 [0]=prev frm [1]=stall ticks [3]=warn-shown [4]=motor-fired [5]=clean-exit marker
 *   MENU @0x80345020 [0]=cursor(0=R,1=G,2=B,3=RST,4=YEAR,5=MON,6=DAY) [1]=wbactive [2]=btn-handled
 *                    [3..5]=RGB gains [6]=loaded-from-NVM-this-boot [7]=last frm (advance detect)
 *                    [8]=last adjust delta (sel-line) [9]=delta-show countdown
 *                    [10]=record latch (decays when frm stops advancing -> buttons poll every call)
 *                    [11]=date-loaded-this-boot [12]=year [13]=month [14]=day
 *                    [17]=fps number (16/18/24) [19]=fps-loaded-this-boot
 *                    [20]=Qp floor (16..26) [21]=qpfloor-loaded-this-boot
 *                    [22]=reel-end auto-stop (1=on,0=off) [23]=autostop-loaded-this-boot
 *                    [24]=bitrate multiplier (1/2/4) [25]=bitrate-loaded-this-boot
 *                    [26]=was-recording latch (rising edge resets the Qp/Sz/Cum trackers)
 *                    [27..34]=manual exposure state (see "Manual exposure" below)
 *                    [35]=resolution mode (0=native 1728x1296, 1=std 1600x1200) [36]=res-loaded */
#ifndef ST
#define ST   ((volatile uint32_t *)0x80345000u)   /* relocated (was 0x342700; code was creeping up) */
#endif
#ifndef MENU
#define MENU ((volatile uint32_t *)0x80345020u)
#endif
/* Targets whose scratch is outside the firmware's zeroed BSS (e.g. the stock-base high-RAM block) set
 * SCRATCH_INIT 1 in their config header: the first osd_main call clears the whole block once, so the
 * load-once flags, cursor state and record latch cannot start from random DRAM. The magic word marks a
 * block that this boot already cleared. */
#ifndef SCRATCH_INIT
#define SCRATCH_INIT 0
#endif
#if SCRATCH_INIT
#ifndef SCRATCH_INIT_WORDS
#define SCRATCH_INIT_WORDS 0x200u       /* 0x800 B = the usual scratch reservation */
#endif
#ifndef SCRATCH_MAGIC_IDX
#define SCRATCH_MAGIC_IDX 0x1FFu        /* last word of that block, above every defined scratch field */
#endif
#ifndef SCRATCH_MAGIC
#define SCRATCH_MAGIC 0x4B44534Bu       /* "KDSK" */
#endif
#endif
#define STALL_THRESH 20         /* OnTimer ticks without a new frame before the REC STALLED warning.
                                 * OnTimer MEASURED at ~2-3 Hz (build 267: ~1 tick per encoded frame, worst
                                 * harmless hiccup = 2 ticks) */
#define MOTOR_STOP_THRESH 30    /* ticks before the clean auto-stop, ~12 s. */
#ifndef MOTOR_STOP_ADDR
#define MOTOR_STOP_ADDR 0x80ddc670u  /* 0dan0's CORRECTED motor-stop (page 14; 0x80ddb670 was a typo) */
#endif
#define DELTA_SHOW 12           /* osd_main calls the sel-line adjust value stays (~2 s: osd_main runs
                                 * only ~0-8 times a second, measured FW 289) */
#define REC_LATCH 4             /* osd_main calls the "recording" gate survives w/o a frm advance */
/* ---- RC min-Qp clamp: off by default ----------------
 * The clamp existed to stop the rate control reaching Qp<=16, believed to crash the encoder. That
 * diagnosis was WRONG: the hard freeze was `jr $k1` in our OnTimer trampoline. Evidence it is
 * unnecessary on Type D:
 *   - the NO-HOOKS build has no clamp at all (RC free to dive to 15-16) -> low Qp does not cause freezes
 *   - build 245 froze with the clamp provably holding at 18 -> freeze without low Qp;
 *   - at x4 the clamp PINS the RC at the floor all capture (Qp 18/18), saturating it so it can never
 *     reach target -> spurious multi-second stalls at ~120-140 frames. Dropping to 16 unpinned it
 *     (Qp 18/16) and the same reel ran past 2000 frames;
 *   - it costs quality by stopping the encoder spending its budget;
 * With QPFLOOR_CLAMP 0 the stub is not compiled, so osd_build.py finds no symbol and skips the hook.
 * The Qp cur/low READOUT stays (read-only, needs no hook) -- still the most useful single number on a
 * frozen screen, and worth watching in case Qp ever dips somewhere unexpected. */
#define QPFLOOR_CLAMP 1
#define QP_FLOOR 20      /* legacy, unused */
/* Qp floor is OFF by default (2026-09-23). Kept as a tunable so a future freeze or a user with odd
 * footage can be investigated WITHOUT shipping new firmware. */
#define QPF_OFF  0       /* menu "-" : write the stock 10 -> clamp inert */
#define QPF_MIN  15
#define QPF_MAX  22
#define QPF_DEF  QPF_OFF
#define QPF_STOCK 10     /* the constant the untouched rate control uses */
#define STOP_THRESH  200        /* stall ticks before AUTO-STOP (inject OK) — tune via on-screen t: */
#define STOP_INJECT_MAX 280     /* stop injecting past this (safe fallback: warn stays, no auto-stop) */
#define WARN_HOLD 150           /* keep the warning on screen ~this long AFTER an auto-stop */
#define WB_STEP 16      /* coarse (Left/Right) */
#define WB_FINE 1       /* fine (+/-) */
#define WB_MAX  999     /* cap so 3-digit display always fits */
/* A WB gain outside WB_OK_MIN..WB_MAX is not a real setting: zeros or stray values in the NVM words, or
 * live registers the stock firmware never wrote. Seen in the field: a unit whose NVM made us apply ~0
 * gains (very dark picture, "WB gains 000,000,000"). Such values are treated as "not set". */
#define WB_OK_MIN 16
#define WB_OK(v) ((v) >= WB_OK_MIN && (v) <= WB_MAX)
#define WB_DEF_R 689    /* stock D preset as read on a working unit -- the start point for a first edit */
#define WB_DEF_G 256    /* when the live gains are not valid */
#define WB_DEF_B 218
/* Menu cursor. REWORKED 2026-09-25: the order below MUST match the on-screen row order top-to-bottom,
 * because Up/Down now walks the rows and the selected VALUE is wrapped in [ ]. */
#define CUR_R    0
#define CUR_G    1
#define CUR_B    2
#define CUR_FPS  3
#if RES_SEL
#define CUR_RES  4
#define CUR_ROWS 1
#else
#define CUR_ROWS 0
#endif
#define CUR_BR   (4 + CUR_ROWS)       /* bitrate multiplier x1..x4 */
#define CUR_AST  (5 + CUR_ROWS)       /* reel-end auto-stop ON/OFF toggle */
#define CUR_QP   (6 + CUR_ROWS)       /* Qp floor: "-" (off) or 15..22 */
#define CUR_EXP  (7 + CUR_ROWS)       /* exposure: Auto / Manual, on the Exp row */
#define CUR_YEAR (8 + CUR_ROWS)
#define CUR_MON  (9 + CUR_ROWS)
#define CUR_DAY  (10 + CUR_ROWS)
#define CUR_RST  (11 + CUR_ROWS)      /* "Reset" -- own row, last in the cycle */
#define CUR_MAX  (11 + CUR_ROWS)
/* Set to 0 to draw ONLY in preview -> a ZERO-DRAWING window during recording.
 * Set back to 1 to restore the normal OSD. */
#define OSD_DRAW_WHILE_REC 1
/* Override stock WB controls. */
#define WB_OVERRIDE 1
#ifndef BR_VAL_ADDR
#define BR_VAL_ADDR  0x8034533cu  /* scratch: LIVE bitrate multiplier, read by bitrate_stub at record-init
                                   * (hooked at 0x80240588). Fed from MENU[24] by osd_main -> the BR menu
                                   * item picks the bitrate without a reflash. */
#endif
/* Bitrate multiplier, menu-selectable: x1 (~8Mbps, stock) / x2 (~16) / x4 (~32).
 * BR_DEF is the fallback when the persisted slot is empty/invalid; build.py --br-default
 * overrides it so a card/rate test needs no menu input (Type E scratch is zeroed each boot). */
#ifndef BR_DEF
#define BR_DEF 4
#endif
/* FPS the menu falls back to when the persisted slot is empty/invalid, and what RST restores.
 * build.py passes -DFPS_DEFAULT=<n> from the target module (target.FPS_DEFAULT); 18 is the default
 * across all targets. Playback only -- capture is motor-paced, so fps does not change the
 * bytes/second the card has to absorb; only BR and resolution do. */
#ifndef FPS_DEFAULT
#define FPS_DEFAULT 18
#endif
#define BR_OK(v) ((v) == 1u || (v) == 2u || (v) == 4u)
#ifndef QPFLOOR_ADDR
#define QPFLOOR_ADDR 0x80345338u  /* scratch: LIVE RC min-Qp floor. */
#endif
#ifndef FPS_VAL_ADDR
#define FPS_VAL_ADDR 0x80345100u  /* scratch: N=fps*3000 (48000/54000/72000); fps_stub reads it @record-init */
#endif
#define YEAR_COARSE 10  /* Left/Right step on the year field (+/- = fine ±1) */
#define YEAR_MIN 1980   /* FAT 1980 floor */
#define YEAR_MAX 2100

static uint32_t rd(uint32_t a) { return *(volatile uint32_t *)a; }
static void wr(uint32_t a, uint32_t v) { *(volatile uint32_t *)a = v; }

/* ---- Manual exposure --------------------------------------------------------------------------------
 * Why: on dense film the stock AE runs above 1/120 s, where it only allows 1/120 s steps (8333, 16666
 * us). When the right value falls between two steps it flips between them: one-stop pumping. Manual
 * exposure holds one value instead.
 * Stock AE (3A callbacks: init 0x802b683c, per-frame 0x802b6a08) applies its result through the sensor
 * driver: SET_EXP(0, exposure_us, ...) @0x801df99c and SET_GAIN(0, gain_x100, ...) @0x801df88c. The
 * build swaps the jal target at those 8 call sites for the wrappers below (plain C, normal ABI). In
 * manual they substitute our values; in auto they only record what AE asked for, so manual starts
 * from the current picture. Persisted in NVM words 16/17 (load_ae_once); Reset or Left/- past the
 * minimum returns to auto. Reel-end detection is held off in manual (it reads the AE result).
 *   MENU[27] = 1 manual   MENU[28] = manual exposure (us)   MENU[29] = manual gain (x100)
 *   MENU[30] = last AE exposure   MENU[31] = last AE gain   MENU[32] = restore-AE bits after manual
 *   MENU[33] = loaded-from-NVM-this-boot   MENU[34] = reel-end grace countdown after manual */
#define AE_LOCK  1
#define AE_EXP_MIN 20u
#define AE_GRACE   40u      /* encoded frames (~20 s) after Manual->Auto before reel-end detection resumes:
                             * in manual the AE result drifts to an extreme (open loop), and until it
                             * settles again it can look like "no film" (seen on device) */
#define AE_EXP_MAX 33000u   /* ~one frame at 30 Hz. Dense film runs AE at 8000-16000 us (forum report) */
extern uint32_t set_exp(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3);    /* 0x801df99c */
extern uint32_t set_gain(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3);   /* 0x801df88c */
/* The per-frame AE (0x802b6a08, every 3rd frame) only WRITES the sensor when its own result changed:
 * it ORs "changed" bits into 0x80f8245c (bit0 exposure, bit1 gain), read right after these calls, and
 * the apply functions 0x802b620c / 0x802b61b4 write the register only if the bit is set. AE settled ->
 * no bits -> our value would never reach the sensor (seen on device: only the first press took effect).
 * So: in manual, set the bit ourselves; back in auto (MENU[32] bits), set it once to restore AE's own. */
#ifndef AE_FLAGS
#define AE_FLAGS 0x80f8245cu
#endif
/* Other stock globals read by the OSD/AE code. Type D defaults; a target header overrides. */
#ifndef AE_CUR_EXP
#define AE_CUR_EXP   0x80f82584u   /* AE's own exposure result (diagnostic + manual-entry seed) */
#endif
#ifndef AE_MODE
#define AE_MODE      0x80f8258cu   /* AE mode field 1..4 (diagnostic) */
#endif
#ifndef AE_GAIN_ADDR
#define AE_GAIN_ADDR 0x80f82598u   /* AE's own gain result (shown as "Gain") */
#endif
#ifndef RES_W_ADDR
#define RES_W_ADDR   0x80ddc718u   /* encode mode table idx 0: width */
#endif
#ifndef RES_H_ADDR
#define RES_H_ADDR   0x80ddc71cu   /* encode mode table idx 0: height */
#endif
#ifndef CTX_ADDR
#define CTX_ADDR     0x80e974dcu   /* -> encoder context while a recording is set up */
#endif
#ifndef MOVIE_STATE_ADDR
#define MOVIE_STATE_ADDR 0x80e0a624u  /* movie state byte: 10 = recording, 8 = preview */
#endif
#ifndef DISP_HANDLE_ADDR
#define DISP_HANDLE_ADDR 0x80e08df0u  /* handle of display pool O1; resolve() gives the OSD buffer */
#endif

/* Inline-asm fragments that contain absolute addresses. The defaults below are the Type D text
 * exactly as it was before the target split; a target header replaces these strings wholesale. */
#ifndef FPS_LOAD_ASM
#define FPS_LOAD_ASM     "  lui   $7, 0x8034\n  lw    $7, 0x5100($7)\n"
#endif
#ifndef FPS_DEF_ASM
#if FPS_DEFAULT == 16
#define FPS_DEF_ASM      "0xbb80"      /* 16 * 3000 */
#elif FPS_DEFAULT == 20
#define FPS_DEF_ASM      "0xea60"      /* 20 * 3000 */
#elif FPS_DEFAULT == 24
#define FPS_DEF_ASM      "0x11940"     /* 24 * 3000 */
#else
#define FPS_DEF_ASM      "0xd2f0"      /* 18 * 3000 (Type D default) */
#endif
#endif
#ifndef BR_LOAD_ASM
#define BR_LOAD_ASM      "  lui   $1, 0x8034\n  lw    $1, 0x533c($1)\n"
#endif
#ifndef BR_RET_ASM
#define BR_RET_ASM       "0x80240590"
#endif
#ifndef QP_LOAD_ASM
#define QP_LOAD_ASM      "  lui   $3, 0x8034\n  lw    $3, 0x5338($3)\n"
#endif
#ifndef QP_RET_ASM
#define QP_RET_ASM       "0x8024107c"
#endif
#ifndef COMPOSE_LOAD_ASM
#define COMPOSE_LOAD_ASM "  lui   $t9,0x8010\n  ori   $t9,$t9,0xc164\n"
#endif
#ifndef ONTIMER_FRAME_ASM
#define ONTIMER_FRAME_ASM "0xF0"
#endif
#ifndef ONTIMER_PRE_ASM
#define ONTIMER_PRE_ASM   "  sw    $30,0xe8($sp)\n"
#endif
#ifndef ONTIMER_RET_ASM
#define ONTIMER_RET_ASM   "0x8011e34c"
#endif
/* In manual the AE still CALCULATES each cycle (0x801e4854, called only from 0x802b6bdc). It sees the
 * picture at OUR exposure, and if that is darker than it wants, its result climbs without limit: open
 * loop. Besides exposure/gain the result has a 3rd field (0x80f8258c, mode 1..4), applied via
 * 0x802b60fc -> 0x80248124, which pauses an engine, switches its mode and resumes it. Suspected cause of
 * the field stalls (FW 274, dense film, manual ~520 us, REC STALLED after minutes). AE_FREEZE_CALC 1 =
 * skip the calculation in manual: AE state stays frozen at the values from when manual was entered. */
#ifndef AE_FREEZE_CALC
#define AE_FREEZE_CALC 1
#endif
#ifndef AE_DIAG
#define AE_DIAG 0          /* 1 = Gain row shows "w:<AE's own exposure> m:<mode>" while in manual */
#endif
extern uint32_t ae_calc(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4);   /* 0x801e4854 */
#if AE_LOCK && AE_FREEZE_CALC
uint32_t ae_calc_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3, uint32_t a4) {
    if (MENU[27]) return 0;              /* manual: no AE update (caller ignores the return value) */
    return ae_calc(a0, a1, a2, a3, a4);
}
#endif
/* Kodak zoom bug fix (colour bars when zooming out with the frame position near an edge). Runs from
 * after_ontimer: the movie window's OnTimer, the UI context where the clean auto-stop's synchronous send
 * already works. The stock "apply" 0x8011eaa0 sync-sends event 0x04000228 (case 3: preview restart). */
#ifndef ZOOM_FIX
#define ZOOM_FIX 1
#endif
#ifndef FRAME_DIAG
#define FRAME_DIAG 0       /* 1 = test builds: frame-adjust state (zoom, film type, X/Y) + input-rate counters
                            * under the FW tag (they overlap the top of the warning box) */
#endif
#if ZOOM_FIX
extern void fa_apply(void);              /* 0x8011eaa0 */
#ifndef ZREAPPLY
#define ZREAPPLY 0x80345360u             /* scratch: 1 = out of range seen on the previous tick */
#endif
#ifndef DG_CALLS
#define DG_CALLS 0x80345368u             /* scratch (FRAME_DIAG): osd_main calls since the last OnTimer tick */
#endif
#ifndef DG_CPT
#define DG_CPT   0x8034536cu             /* scratch (FRAME_DIAG): osd_main calls in the last full tick */
#endif
#ifndef DG_HCUR
#define DG_HCUR  0x80345370u             /* scratch (FRAME_DIAG): highest hold value in the current press */
#endif
#ifndef DG_HLAST
#define DG_HLAST 0x80345374u             /* scratch (FRAME_DIAG): highest hold value of the last press */
#endif
#ifndef FA_TYPE
#define FA_TYPE  0x80E09F24u             /* guiFlimType: 0/1 = the two film types */
#endif
#ifndef FA_PARAMS
#define FA_PARAMS 0x80E09F3Cu            /* sFrameParams[type], 12 bytes: +0 DzoomIdx, +4 Offset_X, +8 Offset_Y */
#endif
extern void fa_set_x(uint32_t type, int v);   /* 0x801263a8: saved UI setting */
extern void fa_set_y(uint32_t type, int v);   /* 0x8012640c */
/* Measured on device (FW 281-285): the usable offset range shrinks by 2 per zoom step below Z3 --
 * |offset| <= 18 + 2*Z, i.e. 24/22/20/18 at Z3/2/1/0. The stock code silently ignores offsets past that
 * limit (keeps the last valid window position), but a zoom-out never re-checks the position, so an offset
 * that was valid at the old zoom pushes the window off the sensor. Re-applying the same value (FW 284) or a
 * 1-step nudge (FW 285) doesn't help; changing the offset INTO the valid range does. So keep the stored
 * offsets inside the limit: clamp + apply, from the UI-context OnTimer, never while recording, and only once
 * the value has been out of range for 2 ticks (lets the zoom's own preview restart finish first). This also
 * repairs a bad state saved from an earlier session. */
static void fa_put(uint32_t t, int x, int y) {
    volatile int *p = (volatile int *)(FA_PARAMS + t * 12u);
    p[1] = x; p[2] = y; fa_set_x(t, x); fa_set_y(t, y); fa_apply();
}
static int fa_lim(int v, int l) { return v > l ? l : (v < -l ? -l : v); }
static int fa_limit_for(int z) { return (z >= 0 && z < 3) ? 18 + 2 * z : 24; }
/* Hooked in place of the zoom handler's apply call (0x80114ddc): the handler has already stored the new
 * zoom step, so clamp the offsets to its limit BEFORE the one stock apply. The preview restart then starts
 * from a valid position -- no corrupt flash. Runs in the UI task, where this apply is normally called. */
void zoom_apply_hook(void) {
    uint32_t t = *(volatile uint32_t *)FA_TYPE;
    if (t <= 1u) {
        volatile int *p = (volatile int *)(FA_PARAMS + t * 12u);
        int l = fa_limit_for(p[0]), x = fa_lim(p[1], l), y = fa_lim(p[2], l);
        if (x != p[1]) { p[1] = x; fa_set_x(t, x); }
        if (y != p[2]) { p[2] = y; fa_set_y(t, y); }
    }
    fa_apply();
}
static void zoom_fix_tick(int recording) {
    uint32_t t = *(volatile uint32_t *)FA_TYPE;
    volatile int *p; int l, x, y;
    if (recording || t > 1u) { *(volatile uint32_t *)ZREAPPLY = 0; return; }
    p = (volatile int *)(FA_PARAMS + t * 12u);
    l = fa_limit_for(p[0]);
    x = fa_lim(p[1], l); y = fa_lim(p[2], l);
    if (x == p[1] && y == p[2]) { *(volatile uint32_t *)ZREAPPLY = 0; return; }
    if (*(volatile uint32_t *)ZREAPPLY < 1u) { *(volatile uint32_t *)ZREAPPLY = 1u; return; }   /* 1st tick: wait */
    *(volatile uint32_t *)ZREAPPLY = 0;
    fa_put(t, x, y);
}
#endif
#if AE_LOCK
uint32_t ae_exp_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    if (MENU[27]) { a1 = MENU[28]; wr(AE_FLAGS, rd(AE_FLAGS) | 1u); }
    else { MENU[30] = a1; if (MENU[32] & 1u) { wr(AE_FLAGS, rd(AE_FLAGS) | 1u); MENU[32] &= ~1u; } }
    return set_exp(a0, a1, a2, a3);
}
uint32_t ae_gain_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    if (MENU[27]) { a1 = MENU[29]; wr(AE_FLAGS, rd(AE_FLAGS) | 2u); }
    else { MENU[31] = a1; if (MENU[32] & 2u) { wr(AE_FLAGS, rd(AE_FLAGS) | 2u); MENU[32] &= ~2u; } }
    return set_gain(a0, a1, a2, a3);
}
#endif

/* D setdate() @0x80069ea0 (fingerprinted from A/B/C's 0x693a0, real offset +0xB00; writes RTC HW regs
 * 0xb0060010/04; sig (year,month,day,0), returns 0 on success). Verified on device build 170: stamps
 * the recorded file's date. We store y/m/d in NVM (words 8/9/10) + MENU[12..14], apply at boot + on
 * every edit. RTC not battery-backed -> "set-and-sticks" (reapply each boot). */
#ifndef SETDATE_ADDR
#define SETDATE_ADDR 0x80069ea0u
#endif
typedef int (*setdate_fn)(int y, int m, int d, int a4);
static void apply_date(void) {
    wr(NVM_YEAR, MENU[12]); wr(NVM_MON, MENU[13]); wr(NVM_DAY, MENU[14]);   /* persist */
    ((setdate_fn)SETDATE_ADDR)((int)MENU[12], (int)MENU[13], (int)MENU[14], 0);
}

/* framerate stub: hooked at 0x1f20c8 (replaces `li a3,N; sw a3,0(a1)`). Reads N (=fps*3000) from
 * scratch FPS_VAL_ADDR (set each frame by osd_main from the menu setting), defaults to FPS_DEF_ASM
 * if unset (0xd2f0 = 18 fps), writes it to *(a1) (the record-rate
 * field). Touches only a3 -> preserves the caller's v0/etc used after the call. (a1=$5, a3=$7, ra=$31.) */
__asm__(
    ".set noreorder\n"
    ".globl fps_stub\n"
    "fps_stub:\n"
    FPS_LOAD_ASM
    "  bnez  $7, 1f\n"
    "  nop\n"
    "  ori   $7, $0, " FPS_DEF_ASM "\n"     /* default if scratch unset */
    "1:\n"
    "  sw    $7, 0($5)\n"          /* *(a1) = N */
    "  jr    $31\n"
    "  nop\n"
    ".set reorder\n"
);
#if RES_SEL
#ifndef RES_STATE_HI_ASM
#define RES_STATE_HI_ASM "0x80e1"
#endif
#ifndef RES_STATE_LO_ASM
#define RES_STATE_LO_ASM "-0x59dc"
#endif
#ifndef RES_NVM_LO_ASM
#define RES_NVM_LO_ASM   "-0x5250"
#endif
#ifndef RES_TBL_HI_ASM
#define RES_TBL_HI_ASM   "0x80de"
#endif
#ifndef RES_W_LO_ASM
#define RES_W_LO_ASM     "-0x38e8"
#endif
#ifndef RES_H_LO_ASM
#define RES_H_LO_ASM     "-0x38e4"
#endif
/* Sync encode-mode idx0 (RES_W_ADDR/RES_H_ADDR) from NVM_RES before GetMovieSizeWidth (0x80115710) returns,
 * so preview setup on entering the Record screen after boot already sees the persisted resolution
 * (osd_main runs only after preview frames start, which is too late for frame 0). */
__asm__(
    ".set noreorder\n"
    ".set noat\n"
    ".globl res_width_hook\n"
    "res_width_hook:\n"
    "  lui   $1, " RES_STATE_HI_ASM "\n"
    "  lbu   $8, " RES_STATE_LO_ASM "($1)\n"   /* MOVIE_STATE_ADDR (10 = recording) */
    "  ori   $9, $0, 10\n"
    "  beq   $8, $9, 8f\n"
    "  lw    $8, " RES_NVM_LO_ASM "($1)\n"     /* NVM_RES (delay slot) */
    "  beqz  $8, 8f\n"
    "  ori   $9, $0, 1\n"
    "  bne   $8, $9, 7f\n"
    "  ori   $10, $0, 1600\n"
    "  b     6f\n"
    "  ori   $11, $0, 1200\n"
    "7:\n"
    "  ori   $9, $0, 2\n"
    "  bne   $8, $9, 8f\n"
    "  ori   $10, $0, 1728\n"
    "  ori   $11, $0, 1296\n"
    "6:\n"
    "  lui   $1, " RES_TBL_HI_ASM "\n"
    "  sw    $10, " RES_W_LO_ASM "($1)\n"      /* RES_W_ADDR */
    "  sw    $11, " RES_H_LO_ASM "($1)\n"      /* RES_H_ADDR */
    "8:\n"
    "  addiu $sp, $sp, -8\n"
    "  j     0x80115718\n"
    "  sll   $2, $4, 4\n"
    ".set at\n"
    ".set reorder\n"
);
#endif
/* --- bitrate stub (hooked at 0x80240588) ----------------------------------------------------
 * Record-init computes the encoder target bitrate as  *(s0+0x50) = *(s1+0x18) << 3  -- a SHIFT, so the
 * stock lever only reaches powers of two (shift3=x1, 4=x2, 5=x4...). We replace the `sll v1,v1,3` with
 * `j bitrate_stub` so we can multiply by an ARBITRARY factor (x3!) taken from scratch, i.e. from the BR
 * menu item -- no reflash to change bitrate. NOTE the j's delay slot is the original `sw v1,0x50(s0)`,
 * which still runs and stores the UNSHIFTED value; we simply redo the store with the right one here.
 * This site runs ONCE per recording (record-init), not per frame, so it is far lower risk than a
 * per-frame hook. $at is used as the temp (nothing live in it); v1=$3 raw value, s0=$16 config struct. */
__asm__(
    ".set noreorder\n"
    ".set noat\n"
    ".globl bitrate_stub\n"
    "bitrate_stub:\n"
    BR_LOAD_ASM
    "  sltiu $4, $1, 5\n"   /* a0 = (m<5)?   a0 is DEAD here (0x240590 reloads it) */
    "  beqz  $4, 9f\n"   /* m >= 5 -> default */
    "  nop\n"
    "  bnez  $1, 8f\n"   /* m != 0 -> use it */
    "  nop\n"
    "9:\n"
    "  ori   $1, $0, 4\n"   /* 0 / unset / out of range -> x4 */
    "8:\n"
    "  sll   $4, $3, 3\n"   /* a0 = base = raw<<3  (== the stock x1 bitrate) */
    "  move  $3, $0\n"   /* v1 = 0 */
    "3:\n"
    "  addu  $3, $3, $4\n"   /* v1 += base */
    "  addiu $1, $1, -1\n"
    "  bnez  $1, 3b\n"   /* v1 = base*m, shifts+adds only; m=4 gives raw<<5 == the original x4 patch */
    "  nop\n"
    "  sw    $3, 0x50($16)\n"   /* redo the store with the correct bitrate */
    "  j     " BR_RET_ASM "\n"
    "  nop\n"
    ".set at\n"
    ".set reorder\n"
);

/* --- RC min-Qp floor stub (hooked at 0x80241074) --------------------------------------------
 * The per-frame rate control (0x80240f94, called every frame from EncFrameStart 0x8023f814) computes
 *     effective Qp = min( targetQp , max( cap , 10 ) )
 * at 0x80241070-0x80241084 and stores it via its SOLE writer 0x80241114 `sw v0,40(s2)` (s2 = ctx+0x6c,
 * so the stored field is ctx+0x94).
 * osd_build.py replaces `slti a1,s4,10` + `li v1,10` with `j qpfloor_stub` + nop; we rebuild those SAME
 * two values from a LIVE floor (QPFLOOR_ADDR, fed by the QpF menu) and return to 0x8024107c
 * (`movz v1,s4,a1` = max(cap,floor)). Clobbers ONLY v1($3)/a1($5) -- exactly what the two replaced
 * instructions clobbered; v0 (targetQp) and s4 (cap, $20) untouched, no stack use.
 * Guard: a floor outside 10..40 (uninitialised/garbage scratch) falls back to 10. */
#if QPFLOOR_CLAMP
__asm__(
    ".set noreorder\n"
    ".globl qpfloor_stub\n"
    "qpfloor_stub:\n"
    QP_LOAD_ASM
    "  sltiu $5, $3, 10\n"   /* a1 = (floor < 10) */
    "  bnez  $5, 9f\n"   /* below stock -> use stock */
    "  nop\n"
    "  sltiu $5, $3, 41\n"   /* a1 = (floor < 41) */
    "  bnez  $5, 8f\n"   /* 10..40 -> use it */
    "  nop\n"
    "9:\n"
    "  ori   $3, $0, 10\n"   /* unset / out of range -> the stock constant, clamp inert */
    "8:\n"
    "  slt   $5, $20, $3\n"   /* a1 = (cap < floor)  [s4 = $20] */
    "  j     " QP_RET_ASM "\n"   /* back into the RC at `movz v1,s4,a1` */
    "  nop\n"
    ".set reorder\n"
);
#endif
/* load persisted FPS choice once per boot 16, 18, 20 or 24 (default FPS_DEFAULT: 18) */
static void load_fps_once(void) {
    if (MENU[19]) return;
    MENU[19] = 1;
    uint32_t v = rd(NVM_FPSN);
    MENU[17] = (v == 16 || v == 24 || (FPS_20 && v == 20)) ? v : FPS_DEFAULT;
}
#if RES_SEL
/* load the persisted resolution once per boot. NVM stores 1=std, 2=native; 0/unset = build default. */
static void load_res_once(void) {
    uint32_t v;
    if (MENU[36]) return;
    MENU[36] = 1;
    v = rd(NVM_RES);
    if (v == 1u) MENU[35] = 1;
    else if (v == 2u) MENU[35] = 0;
    else MENU[35] = (RES_DEF_WIDTH == (int)RES_STD_W) ? 1u : 0u;
}
#endif
/* load the persisted Qp floor once per boot. 0 = OFF; anything outside 15..22 also falls back to OFF. */
static void load_qpf_once(void) {
    if (MENU[21]) return;
    MENU[21] = 1;
    uint32_t v = rd(NVM_QPF);
    MENU[20] = (v >= QPF_MIN && v <= QPF_MAX) ? v : QPF_OFF;
}
/* load the persisted bitrate multiplier once per boot (default BR_DEF; clamp into range) */
static void load_br_once(void) {
    if (MENU[25]) return;
    MENU[25] = 1;
    uint32_t v = rd(NVM_BR);
    MENU[24] = BR_OK(v) ? v : BR_DEF;   /* allow-list: a stale 3 from the test builds falls back to x4 */
}
/* load persisted reel-end auto-stop choice once per boot. NVM holds a DISABLE flag, so a fresh unit
 * (0) defaults to ON; only an explicit 1 (user turned it off) disables it. */
static void load_ast_once(void) {
    if (MENU[23]) return;
    MENU[23] = 1;
    MENU[22] = (rd(NVM_AST) == 1u) ? 0u : 1u;
}

/* --- pool+0 (column-major, X-flipped) draw helpers --- */
static void cclr(volatile uint8_t *p0, int X0, int Y0, int w, int h, uint8_t v) {
    int xx, yy; for (xx = 0; xx < w; xx++) { volatile uint8_t *col = p0 + (863 - (X0 + xx)) * SH + Y0; for (yy = 0; yy < h; yy++) col[yy] = v; }
}
static void cchar(volatile uint8_t *p0, int X, int Y, unsigned char c, uint8_t col) {
    const unsigned char *g = &g_font[c * 12]; int r, b;
    for (r = 0; r < 12; r++) { unsigned char bits = g[r]; for (b = 0; b < 8; b++) if (bits & (0x80 >> b)) p0[(863 - (X + b)) * SH + (Y + r)] = col; }
}
static int cstr(volatile uint8_t *p0, int X, int Y, const char *s, uint8_t col) {
    while (*s) { cchar(p0, X, Y, (unsigned char)*s, col); X += 7; s++; } return X;
}
static int ndig(int v) { int n = (v <= 0) ? 1 : 0; if (v < 0) n++; while (v) { n++; v /= 10; } return n; }
static int cnum(volatile uint8_t *p0, int X, int Y, int v, uint8_t col) {
    char t[12]; int n = 0;
    if (v < 0) { cchar(p0, X, Y, '-', col); X += 7; v = -v; }
    if (v == 0) { cchar(p0, X, Y, '0', col); return X + 7; }
    while (v > 0 && n < 11) { t[n++] = (char)('0' + (v % 10)); v /= 10; }
    while (n > 0) { cchar(p0, X, Y, t[--n], col); X += 7; }
    return X;
}
/* [ ] around the value currently being edited. Drawn only for the selected item, so exactly one value
 * on screen is ever bracketed. */
static int cbr(volatile uint8_t *p0, int X, int Y, int on, const char *br, uint8_t col) {
    return on ? cstr(p0, X, Y, br, col) : X;
}
static int cfix(volatile uint8_t *p0, int X, int Y, int v, int nd, uint8_t col) {
    int i, pw = 1; if (v < 0) v = 0;
    for (i = 1; i < nd; i++) pw *= 10;
    for (i = 0; i < nd; i++) { cchar(p0, X, Y, (char)('0' + (v / pw) % 10), col); X += 7; pw /= 10; }
    return X;
}

/* --- menu input: recording-only ---
 * osd_main runs only ~0-8 times a second (measured, FW 289), so polling the live key state missed quick
 * taps that began and ended between two calls. Instead, count presses where the stock key driver
 * (0x8023af10) reports them: it calls the function pointer at KEY_CB as cb(1, 1, newlyPressedBits) once
 * per debounced press. We put key_cb_hook in that pointer (re-checked every osd_main call), count the
 * press, and pass the call on unchanged. handle_buttons then replays every counted press. */
#ifndef KEY_CB
#define KEY_CB   0x80E8B7E0u            /* stock key-event callback pointer */
#endif
#ifndef KCB_ORIG
#define KCB_ORIG 0x80345378u            /* scratch: the stock callback we wrapped */
#endif
#ifndef KQ
#define KQ       ((volatile uint32_t *)0x80345380u)   /* scratch: pending presses per key, 6 words */
#endif
static const uint32_t kq_bits[6] = { 0x001, 0x002, 0x004, 0x008, 0x100, 0x200 };  /* Up Dn L R - + */
uint32_t key_cb_hook(uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    uint32_t (*orig)(uint32_t, uint32_t, uint32_t, uint32_t) =
        (uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))rd(KCB_ORIG);
    if (a1 == 1u) { int i; for (i = 0; i < 6; i++) if (a2 & kq_bits[i]) KQ[i]++; }
    return orig ? orig(a0, a1, a2, a3) : 0u;
}
static void key_install(void) {
    uint32_t cur = rd(KEY_CB);
    if (cur && cur != (uint32_t)key_cb_hook) { wr(KCB_ORIG, cur); wr(KEY_CB, (uint32_t)key_cb_hook); }
}
static void do_button(uint32_t code);
static void handle_buttons(int rec) {
    int i;
    key_install();
    for (i = 0; i < 6; i++) {
        uint32_t n = KQ[i];
        if (!n) continue;
        KQ[i] -= n;                               /* keep any press that lands while we work */
        if (rec) while (n--) do_button(kq_bits[i]);   /* outside recording: presses are dropped */
    }
}
static void do_button(uint32_t code) {
    if (code == 0x001) { MENU[0] = (MENU[0] == 0) ? CUR_MAX : MENU[0] - 1; MENU[2] = 1; MENU[8] = 0; MENU[9] = 0; return; }  /* Up: also clear sel delta */
    if (code == 0x002) { MENU[0] = (MENU[0] + 1) % (CUR_MAX + 1); MENU[2] = 1; MENU[8] = 0; MENU[9] = 0; return; }           /* Down */

    int dir, coarse;
    if (code == 0x008) { dir = 1; coarse = 1; }        /* Right: coarse + */
    else if (code == 0x004) { dir = -1; coarse = 1; }  /* Left:  coarse - */
    else if (code == 0x200) { dir = 1; coarse = 0; }   /* Plus:  fine + */
    else if (code == 0x100) { dir = -1; coarse = 0; }  /* Minus: fine - */
    else return;                                       /* other buttons ignored */

    MENU[2] = 1;
    if (MENU[0] == CUR_FPS) {                    /* FPS: toggle 16 <-> 18 <-> (20) <-> 24 */
        int v = (int)MENU[17];
#if FPS_20
        if (dir > 0) v = (v == 16) ? 18 : ((v == 18) ? 20 : ((v == 20) ? 24 : 16));
        else         v = (v == 24) ? 20 : ((v == 20) ? 18 : ((v == 18) ? 16 : 24));
#else
        if (dir > 0) v = (v == 16) ? 18 : ((v == 18) ? 24 : 16);
        else         v = (v == 24) ? 18 : ((v == 16) ? 24 : 16);
#endif
        MENU[17] = (uint32_t)v;
        wr(NVM_FPSN, MENU[17]);                  /* persist */
        MENU[8] = 0;                             /* no sel-delta for a toggle */
        return;
    }
#if RES_SEL
    if (MENU[0] == CUR_RES) {                    /* resolution: toggle native <-> std; applied
                                                  * when the recording stops and the next one starts */
        uint32_t std = MENU[35] ? 0u : 1u;
        MENU[35] = std;
        wr(NVM_RES, std ? 1u : 2u);              /* persist (< 3 so the stock boot validator keeps it) */
        MENU[8] = 0; MENU[9] = 0;
        return;
    }
#endif
    if (MENU[0] == CUR_QP) {                     /* Qp floor: OFF <-> 15..22 */
        int v = (int)MENU[20];
        if (dir > 0) v = (v == QPF_OFF) ? QPF_MIN : ((v >= QPF_MAX) ? QPF_MAX : v + 1);
        else         v = (v <= QPF_MIN) ? QPF_OFF : v - 1;
        MENU[20] = (uint32_t)v; wr(NVM_QPF, MENU[20]);   /* persist */
        MENU[8] = (uint32_t)dir; MENU[9] = DELTA_SHOW;
        return;
    }
    if (MENU[0] == CUR_BR) {                     /* bitrate: x1..x4, applied at the NEXT record start */
        uint32_t v = MENU[24];                           /* wraps x1 -> x2 -> x4 -> x1, skipping broken x3 */
        if (dir > 0) v = (v == 1u) ? 2u : ((v == 2u) ? 4u : 1u);
        else         v = (v == 4u) ? 2u : ((v == 2u) ? 1u : 4u);
        MENU[24] = v; wr(NVM_BR, v);                     /* persist */
        MENU[8] = (uint32_t)dir; MENU[9] = DELTA_SHOW;
        return;
    }
    if (MENU[0] == CUR_AST) {                    /* auto-stop: any adjust toggles ON <-> OFF */
        if (MENU[27]) { MENU[8] = 0; return; }   /* manual exposure: shown "off (M)", choice kept for Auto */
        MENU[22] = MENU[22] ? 0u : 1u;
        wr(NVM_AST, MENU[22] ? 0u : 1u);         /* persist DISABLE flag (0=on, 1=off) */
        MENU[8] = 0;                             /* no sel-delta for a toggle */
        return;
    }
    if (MENU[0] == CUR_RST) {                    /* RST: reset EVERYTHING - WB back to stock + date + FPS + Qp floor */
        wr(NVM_R, 0); wr(NVM_G, 0); wr(NVM_B, 0);
        MENU[1] = 0;                             /* stop overriding -> back to stock WB preset */
        MENU[12] = 2026; MENU[13] = 1; MENU[14] = 1;   /* date back to 2026-01-01 */
        apply_date();                            /* persist + apply the reset date */
        MENU[17] = FPS_DEFAULT; wr(NVM_FPSN, FPS_DEFAULT);   /* FPS back to the build default */
#if RES_SEL
        MENU[35] = (RES_DEF_WIDTH == (int)RES_STD_W) ? 1u : 0u;
        wr(NVM_RES, 0u);                         /* 0 = target default */
#endif
        MENU[22] = 1; wr(NVM_AST, 0);            /* reel-end auto-stop back to default ON */
        MENU[20] = QPF_DEF; wr(NVM_QPF, QPF_DEF); /* Qp floor back to OFF */
        MENU[24] = BR_DEF; wr(NVM_BR, BR_DEF);   /* bitrate back to default x4 */
        if (MENU[27]) { MENU[32] = 3u; MENU[34] = AE_GRACE; }   /* AE back to auto: re-send AE's own
                                                                  * exp+gain once, let AE settle first */
        MENU[27] = 0; wr(NVM_AEXP, 0u);
        MENU[8] = 0;                             /* no delta shown for RST */
        return;
    }
    if (MENU[0] == CUR_EXP) {                    /* exposure: first press -> Manual at the current values */
        if (MENU[27] && dir < 0 && MENU[28] <= AE_EXP_MIN) {   /* past the bottom -> back to Auto */
            MENU[27] = 0; MENU[32] = 3u; MENU[8] = 0; MENU[34] = AE_GRACE;
            wr(NVM_AEXP, 0u);                    /* persist Auto */
            return;
        }
        if (!MENU[27]) {
            uint32_t e = MENU[30], g = MENU[31];
            if (e < AE_EXP_MIN || e > AE_EXP_MAX) e = rd(AE_CUR_EXP);
            if (e < AE_EXP_MIN || e > AE_EXP_MAX) e = 500u;
            if (g < 100u || g > 1600u) g = 100u;
            MENU[28] = e; MENU[29] = g; MENU[27] = 1;
        }
        uint32_t e = MENU[28];
        if (coarse) e = (dir > 0) ? e * 2u : e / 2u;          /* Left/Right: one stop */
        else        e = (dir > 0) ? e + (e >> 4) + 1u : e - (e >> 4) - 1u;   /* +/-: ~6% */
        if (e < AE_EXP_MIN) e = AE_EXP_MIN; if (e > AE_EXP_MAX) e = AE_EXP_MAX;
        MENU[28] = e;
        wr(NVM_AEXP, e); wr(NVM_AGAIN, MENU[29]);   /* persist */
        MENU[8] = 0;
        return;
    }
    if (MENU[0] >= CUR_YEAR && MENU[0] <= CUR_DAY) {  /* date fields: YEAR / MON / DAY */
        int f = (int)MENU[0] - CUR_YEAR;          /* 0=year, 1=month, 2=day */
        int slot = 12 + f;
        int val = (int)MENU[slot];
        int step = 1;
        if (f == 0) { step = coarse ? YEAR_COARSE : 1; val += dir * step;
                      if (val < YEAR_MIN) val = YEAR_MIN; if (val > YEAR_MAX) val = YEAR_MAX; }
        else if (f == 1) { val += dir;                                   /* month wraps 1..12 */
                      if (val > 12) val = 1; if (val < 1) val = 12; }
        else { val += dir; if (val < 1) val = 31; if (val > 31) val = 1; } /* day wraps 1..31 */
        MENU[slot] = (uint32_t)val;
        MENU[8] = (uint32_t)(dir * step); MENU[9] = DELTA_SHOW;
        apply_date();   /* persist + LIVE apply via setdate: the RTC tracks each edit, so on Stop the
                         * CURRENT video (file date = RTC at close) gets the set date. The floor-NOP
                         * means every year applies cleanly, so no intermediate-value stickiness. */
        return;
    }
    /* WB fields (R/G/B) */
    int delta = dir * (coarse ? WB_STEP : WB_FINE);
    if (!MENU[1]) {                              /* first edit: start from the live gains... */
        uint32_t r = rd(WB_R), g = rd(WB_G), b = rd(WB_B);
        if (!(WB_OK(r) && WB_OK(g) && WB_OK(b))) { r = WB_DEF_R; g = WB_DEF_G; b = WB_DEF_B; }   /* ...if sane */
        MENU[3] = r; MENU[4] = g; MENU[5] = b; MENU[1] = 1;
    }
    int idx = 3 + ((int)MENU[0] - CUR_R);        /* R/G/B are cursor 0/1/2 -> MENU[3/4/5] */
    int v = (int)MENU[idx] + delta;
    if (v < WB_OK_MIN) v = WB_OK_MIN; if (v > WB_MAX) v = WB_MAX;   /* stay in the range load_wb_once accepts */
    MENU[idx] = (uint32_t)v;
    MENU[8] = (uint32_t)delta; MENU[9] = DELTA_SHOW;   /* show last adjust briefly, then auto-clear */
    wr(NVM_R, MENU[3]); wr(NVM_G, MENU[4]); wr(NVM_B, MENU[5]);  /* persist */
}
/* load persisted WB once per boot (scratch resets on power-cycle) */
static void load_wb_once(void) {
    if (MENU[6]) return;
    uint32_t r = rd(NVM_R), g = rd(NVM_G), b = rd(NVM_B);
    if (WB_OK(r) && WB_OK(g) && WB_OK(b)) { MENU[3] = r; MENU[4] = g; MENU[5] = b; MENU[1] = 1; }   /* else: stock WB */
    MENU[6] = 1;
}
/* restore a persisted manual exposure once per boot (MENU[33] = loaded). Anything out of range = Auto. */
static void load_ae_once(void) {
    if (MENU[33]) return;
    MENU[33] = 1;
    uint32_t e = rd(NVM_AEXP), g = rd(NVM_AGAIN);
    if (e >= AE_EXP_MIN && e <= AE_EXP_MAX) {
        MENU[28] = e; MENU[29] = (g >= 100u && g <= 1600u) ? g : 100u; MENU[27] = 1;
    }
}
/* restore persisted date once per boot + apply via setdate (scratch resets on power-cycle). Called
 * from osd_main (camera pipeline up -> RTC driver ready). Defaults to 2026-01-01 if NVM is unset. */
static void load_date_once(void) {
    if (MENU[11]) return;
    MENU[11] = 1;
    uint32_t y = rd(NVM_YEAR), mo = rd(NVM_MON), d = rd(NVM_DAY);
    if (y >= YEAR_MIN && y <= YEAR_MAX && mo >= 1 && mo <= 12 && d >= 1 && d <= 31) {
        MENU[12] = y; MENU[13] = mo; MENU[14] = d;
    } else { MENU[12] = 2026; MENU[13] = 1; MENU[14] = 1; }   /* sensible default (better than stock 2022) */
    ((setdate_fn)SETDATE_ADDR)((int)MENU[12], (int)MENU[13], (int)MENU[14], 0);
}
/* Apply our WB AFTER orig() (stock writes the fixed preset each frame; we override it). Applied
 * whenever WB is active (saved/edited) regardless of preview vs recording -> WYSIWYG in preview,
 * and it no longer snaps back to stock when a recording stalls. Menu INPUT stays recording-only
 * (handle_buttons), so preview can't be edited; it only reflects the already-set value. */
static void apply_wb(void) {
    if (!MENU[1]) return;
    wr(WB_R, MENU[3]); wr(WB_G, MENU[4]); wr(WB_B, MENU[5]);
    wr(WB_R2, MENU[3]); wr(WB_G2, MENU[4]); wr(WB_B2, MENU[5]);
}

/* --- blank-frame (reel-end) detection via auto-exposure (0x80f82594, microseconds) ---
 * Measured on device: no reel (bare white backlight) ~118us; gray leader (reel start/end) ~204us;
 * real footage ~340us (lightest) .. ~1000us (darkest). Low Exp = blank. ARM on real footage first so
 * the START leader can't trigger, then N consecutive blank frames at the END = reel ran out. */
#ifndef EXP_ADDR
#define EXP_ADDR   0x80f82594u
#endif
#define BLANK_EXP  150u    /* Exp below this = NO FILM (bare white backlight ~118us). NOT the gray leader
                            * (~204us): bright white FOOTAGE overlaps it (~203us, and briefly dips to ~158us
                            * on very white frames) so exposure can't separate them. Anchor on the distinct
                            * white RUN-OFF (~118us, AE at min) that footage never sustains. 150 = ~32us above
                            * the run-off, just under the briefest footage dip (158) -> the 20-frame run does
                            * the rest (a momentary white dip never lasts 20 consecutive frames). */
#define ARM_EXP    320u    /* Exp above this = real footage -> arm the detector */
#define BLANK_WARN 2u      /* show the reel-end warning after this many consecutive blank frames */
#define BLANK_STOP 20u     /* auto-stop after this many consecutive blank frames (~10s @ ~2 enc-fps); the
                            * margin also guards against a long bright footage shot false-triggering */
#ifndef BLK_ARMED
#define BLK_ARMED  0x80345300u  /* scratch: 1 once real footage was seen this recording */
#endif
#ifndef BLK_COUNT
#define BLK_COUNT  0x80345304u  /* scratch: consecutive blank-frame run length */
#endif
#ifndef BLK_DONE
#define BLK_DONE   0x80345308u  /* scratch: 1 after a reel-end auto-stop -> persist the "REEL ENDED"
                                 * message in preview (so an away user sees what happened); cleared when
                                 * the next recording starts */
#endif
#ifndef QPMIN_ADDR
#define QPMIN_ADDR 0x80345310u  /* scratch: lowest raw Qp seen this recording (diagnostic; a frozen screen
                                 * then shows how low Qp went before a freeze). Reset to 99 when not recording. */
#endif
#ifndef SZMAX_ADDR
#define SZMAX_ADDR 0x80345328u  /* scratch: max per-frame encoded size (bytes) this recording. The size is
                                 * *(ctx+0xd8) (device-confirmed: updates per frame, ~170-300KB at x4). A huge
                                 * max just before a freeze = encoder output-buffer overrun. Reset when idle. */
#endif
#ifndef CUMB_ADDR
#define CUMB_ADDR  0x8034532cu  /* scratch: cumulative encoded bytes this recording (+= *(ctx+0xd8) each new
                                 * frame). Shown in MiB. Reveals if a freeze clusters at a byte boundary (file
                                 * 2/4GiB, or an SD allocation-unit / FAT boundary). 32-bit OK (<4GiB cap). */
#endif
#ifndef QPRAW_ADDR
#define QPRAW_ADDR 0x80345330u  /* scratch: raw PRE-clamp current Qp -- the value the rate-control actually
                                 * chose this frame, before our floor clamp overwrites ctx+0x94. Shown as the
                                 * Qp "cur" so a freeze photo reveals the TRUE Qp on the frozen frame (the old
                                 * "cur" read ctx+0x94 AFTER the clamp -> cosmetically pinned to the floor). */
#endif
#ifndef SEED_ADDR
#define SEED_ADDR  0x80345334u  /* scratch: the 3 per-frame-type Qp SEED bytes ctx+0x91/0x92/0x93 packed
                                 * (b0|b1<<8|b2<<16), captured BEFORE we raise them. RC-init copies a seed ->
                                 * ctx+0x94 each frame, so the seeds are the real min-Qp lever (RE build 241).
                                 * Diagnostic: if these read 20-30 while driven Qp shows 15-16 -> a hidden
                                 * ctx+0x94 writer exists (seeds aren't the whole story). */
#endif

/* ---- ERASE CATCHER (diagnostic build 266) --------------------------------------------------
 * Residual known since build 144: in RECORDING the stock UI occasionally wipes our OSD for ~1 frame --
 * the user sees it exactly when the red REC dot is HIDDEN (~every 2s). We keep a SENTINEL = the address
 * of one lit pixel of the "F" in "Frm:". If it is no longer our colour, the OSD was wiped. OnTimer
 * (after_ontimer, which runs right after the stock OnTimer that blinks the icon) checks it and repaints
 * immediately; osd_main checks it too, counting wipes that slipped past OnTimer.
 *   T = wipes caught + repainted in OnTimer      E = wipes that reached osd_main (missed by OnTimer)
 * Readout on the tag line: "FW nnn Tx Ey". T rising, E ~0 => fixed. E rising => erase is elsewhere. */
#define DIAG_ERASE 0   /* 1 = show the T/E/C/G diagnostic counters (build 266-268); the FIX itself is not gated */

/* ---- SMR/Mdat diagnostic build (test only; build.py --smr-diag) -----------------------------
 * The x3/x4 stall leaves the encoder/muxer frozen mid-frame and the file truncated at the last
 * X-aligned chunk, but the static code leaves open WHICH runtime value hits its ceiling. This page
 * prints the encoder bitstream object and the SMR ring directly. All values are relative to their
 * own starts so a 4K screen capture reads them as plain KB numbers.
 *
 * Type D default addresses are the .302 values; targets/type_e_cfg.h overrides with .401. The
 * SMedia BSS is the same layout shifted by 0xE20 (D = E + 0xE20). */
#ifndef SMR_DIAG
#define SMR_DIAG 0
#endif
#if SMR_DIAG
#ifndef SMR_VIDTRIG
#define SMR_VIDTRIG    0x80e3f820u  /* .302 pVidTrigObj stream 0, stride 32 */
#endif
#ifndef SMR_RING
#define SMR_RING       0x80e3ed38u  /* .302 SMR ring ctx stream 0, stride 36 */
#endif
#ifndef SMR_X_ADDR
#define SMR_X_ADDR     0x80e3f2bcu  /* .302 rollback/alignment window X */
#endif
#ifndef SMR_TASK_BYTES
#define SMR_TASK_BYTES 0x80e3f2d0u  /* .302 per-task cumulative queued bytes */
#endif
#ifndef SMR_STOP_ADDR
#define SMR_STOP_ADDR  0x80df1c70u  /* .302 global stop/error code */
#endif
#ifndef SMR_E6F8
#define SMR_E6F8       0x80e3f518u  /* .302 stop/error flag set by stop trigger */
#endif
#ifndef SMR_FREE0
#define SMR_FREE0      0x80e3f2f0u  /* .302 free-space helper word 0 */
#endif
#ifndef SMR_FREE4
#define SMR_FREE4      0x80e3f2f4u  /* .302 free-space helper word 4 */
#endif
#ifndef SMR_QADD
#define SMR_QADD       0x80e3d8ccu  /* .302 AddSavefileQueue per-stream state, stride 12 */
#endif
#ifndef SMR_QSTATE
#define SMR_QSTATE     0x80e3f320u  /* .302 queue sequence/depth bookkeeping, stride 12 */
#endif
#ifndef SMR_QMOD
#define SMR_QMOD       0x80df1dc4u  /* .302 per-stream queue modulo */
#endif
#endif

#ifndef SENT_ADDR
#define SENT_ADDR  0x80345340u  /* scratch: sentinel pixel offset + 1 (0 = invalid / not recording) */
#endif
#ifndef CNT_T_ADDR
#define CNT_T_ADDR 0x80345344u  /* scratch: wipes caught + repainted in OnTimer */
#endif
#ifndef CNT_E_ADDR
#define CNT_E_ADDR 0x80345348u  /* scratch: wipes first seen by osd_main (missed by OnTimer) */
#endif
/* STALL-MARGIN measurement (build 267). The stall thresholds are in OnTimer TICKS, and the tick rate has
 * never been measured -- "20 ticks ~= 1s" was an estimate. So measure, per recording:
 *   A = average ticks per encoded frame (the NORMAL gap)       G = largest gap that RECOVERED, in ticks
 * MOTOR_STOP_THRESH / A = how many normal frame-gaps we tolerate; G / A = worst hiccup that was harmless.
 * Shown on a second line under the build tag while DIAG_ERASE is on. */
#ifndef CNT_C_ADDR
#define CNT_C_ADDR 0x80345354u  /* scratch: wipes caught + repainted right after the compose blit */
#endif
#ifndef GAPMAX_ADDR
#define GAPMAX_ADDR 0x8034534cu /* scratch: largest recovered inter-frame gap this recording (ticks) */
#endif
#ifndef TICKS_ADDR
#define TICKS_ADDR  0x80345350u /* scratch: OnTimer ticks elapsed this recording */
#endif
static uint32_t glyph_px_off(int X, int Y, unsigned char c) {   /* offset+1 of first lit pixel of c at (X,Y) */
    const unsigned char *g = &g_font[c * 12]; int r, b;
    for (r = 0; r < 12; r++) for (b = 0; b < 8; b++)
        if (g[r] & (0x80 >> b)) return (uint32_t)((863 - (X + b)) * SH + (Y + r)) + 1u;
    return 0u;
}
#if SMR_DIAG
static int chex8(volatile uint8_t *p0, int X, int Y, uint32_t v, uint8_t col) {
    int i;
    for (i = 7; i >= 0; i--) {
        uint32_t d = (v >> (i * 4)) & 0xFu;
        unsigned char c = (d < 10u) ? (unsigned char)('0' + d) : (unsigned char)('A' + (d - 10u));
        cchar(p0, X, Y, c, col);
        X += 7;
    }
    return X;
}
#endif
static void draw_version(volatile uint8_t *p0);   /* defined with the warning-area helpers below */
static void rend_p0(volatile uint8_t *p0, int clear) {
#if SMR_DIAG
    /* Full SMR/encoder diagnostic page: 28 rows, every row <=14 chars (7px font, SX=764 -> 100px).
     * Raw 8-hex words for the pointer/state fields, decimal for frame/counter fields. */
    int SX = 764, X, Y;
    int nrows = 28;
    uint32_t ctx = rd(CTX_ADDR);
    int ctxok = (ctx >= 0x80000000u && ctx < 0xb0000000u);
    uint32_t frm = ctxok ? *(volatile uint32_t *)(ctx + 0xd4u) : 0u;
    uint32_t sz  = ctxok ? *(volatile uint32_t *)(ctx + 0xd8u) : 0u;
    Y = 444 - (nrows - 1) * 13;
    if (clear) cclr(p0, SX - 2, Y - 2, 100, nrows * 13 + 4, 0);
    cstr(p0, SX, Y, "SMR DIAG", YEL); Y += 13;
    X = cstr(p0, SX, Y, "Frm:", CYN); X = cnum(p0, X, Y, (int)frm, WHT);
    X = cstr(p0, X, Y, " S:", CYN); cnum(p0, X, Y, (int)(*(volatile uint8_t *)MOVIE_STATE_ADDR), WHT); Y += 13;
    X = cstr(p0, SX, Y, "Cum:", CYN); X = cnum(p0, X, Y, (int)(rd(CUMB_ADDR) >> 20), WHT);
    cstr(p0, X, Y, "M", WHT); Y += 13;
    X = cstr(p0, SX, Y, "Sz:", CYN); X = cnum(p0, X, Y, (int)(sz >> 10), WHT);
    X = cstr(p0, X, Y, "/", WHT); X = cnum(p0, X, Y, (int)(rd(SZMAX_ADDR) >> 10), WHT);
    cstr(p0, X, Y, "K", WHT); Y += 13;
    X = cstr(p0, SX, Y, "Bs0:", CYN); chex8(p0, X, Y, rd(SMR_VIDTRIG + 0x00u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "Bs4:", CYN); chex8(p0, X, Y, rd(SMR_VIDTRIG + 0x04u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "Bs8:", CYN); chex8(p0, X, Y, rd(SMR_VIDTRIG + 0x08u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "BsC:", CYN); chex8(p0, X, Y, rd(SMR_VIDTRIG + 0x0Cu), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R00:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x00u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R04:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x04u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R08:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x08u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R0C:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x0Cu), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R10:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x10u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R14:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x14u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R18:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x18u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R1C:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x1Cu), WHT); Y += 13;
    X = cstr(p0, SX, Y, "R20:", CYN); chex8(p0, X, Y, rd(SMR_RING + 0x20u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "X:", CYN);   chex8(p0, X, Y, rd(SMR_X_ADDR), WHT); Y += 13;
    X = cstr(p0, SX, Y, "Tsk:", CYN); chex8(p0, X, Y, rd(SMR_TASK_BYTES), WHT); Y += 13;
    X = cstr(p0, SX, Y, "Stp:", CYN); chex8(p0, X, Y, rd(SMR_STOP_ADDR), WHT); Y += 13;
    X = cstr(p0, SX, Y, "E6F8:", CYN); chex8(p0, X, Y, rd(SMR_E6F8), WHT); Y += 13;
    X = cstr(p0, SX, Y, "Fr0:", CYN); chex8(p0, X, Y, rd(SMR_FREE0), WHT); Y += 13;
    X = cstr(p0, SX, Y, "Fr4:", CYN); chex8(p0, X, Y, rd(SMR_FREE4), WHT); Y += 13;
    X = cstr(p0, SX, Y, "Mod:", CYN); chex8(p0, X, Y, rd(SMR_QMOD), WHT); Y += 13;
    X = cstr(p0, SX, Y, "QA:", CYN);
    X = cnum(p0, X, Y, (int)rd(SMR_QADD + 0x00u), WHT); X = cstr(p0, X, Y, "/", WHT);
    X = cnum(p0, X, Y, (int)rd(SMR_QADD + 0x04u), WHT); X = cstr(p0, X, Y, "/", WHT);
    cnum(p0, X, Y, (int)rd(SMR_QADD + 0x08u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "QE0:", CYN); chex8(p0, X, Y, rd(SMR_QSTATE + 0x00u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "QE4:", CYN); chex8(p0, X, Y, rd(SMR_QSTATE + 0x04u), WHT); Y += 13;
    X = cstr(p0, SX, Y, "QE8:", CYN); chex8(p0, X, Y, rd(SMR_QSTATE + 0x08u), WHT);
#else
    int SX = 764, X, Y;
    int wrv = rd(WB_R), wgv = rd(WB_G), wbv = rd(WB_B);
    int ex = rd(EXP_ADDR), gn = rd(AE_GAIN_ADDR);
    if (MENU[27]) { ex = (int)MENU[28]; gn = (int)MENU[29]; }   /* manual: show what we apply */
    int resw = rd(RES_W_ADDR), resh = rd(RES_H_ADDR);
    uint32_t ctx = rd(CTX_ADDR);
    int rec = (ctx >= 0x80000000u && ctx < 0xb0000000u);
    int qp = 0, frm = 0;
    if (rec) {
        int v = (int)rd(QPRAW_ADDR); if (v >= 0 && v <= 99) qp = v;   /* raw pre-clamp Qp (set by osd_main) */
        frm = *(volatile int *)(ctx + 0xd4u);
    }
    /* live = a recording is actually running (movie state 10, the same flag the stall guard uses). `rec`
     * (ctx valid) LINGERS in preview after a stop, which keeps the diagnostics on screen on purpose -- but
     * the menu only takes input while recording, so the [ ] cursor and the Reset row are drawn only when
     * live. Otherwise a hint row says where editing works (users read the stale brackets as a live menu). */
    int live = rec && (*(volatile uint8_t *)MOVIE_STATE_ADDR == 10);
    int wbsel = live && MENU[0] <= CUR_B;       /* any WB channel selected -> drop the indent for [ ] */
    int dtsel = live && MENU[0] >= CUR_YEAR && MENU[0] <= CUR_DAY;
    int nrows = rec ? (14 + CUR_ROWS) : 8;   /* rec layout: Reset row (live) or hint row (stopped); preview: + hint row */
    Y = 444 - (nrows - 1) * 13;
    if (clear) cclr(p0, SX - 2, Y - 2, 100, nrows * 13 + 4, 0);   /* 0 = repaint over an already-wiped area */
    if (!live) { cstr(p0, SX, Y, "Edit in REC", WHT); Y += 13; }   /* 11 chars; 14 ("Edit: REC only") clipped the last letter on the LCD */
    if (rec) { wr(SENT_ADDR, glyph_px_off(SX, Y, 'F'));   /* erase sentinel = a lit pixel of this "F" */
               cstr(p0, SX, Y, "Frm:", CYN); cnum(p0, SX + 63 - ndig(frm) * 7, Y, frm, CYN); Y += 13; }
    else wr(SENT_ADDR, 0u);
    /* Single WB row: the LIVE gain registers, which ARE what the menu edits -- apply_wb pushes the
     * setpoint into them earlier in the same osd_main pass, so edits show immediately and there is no
     * need for a separate "WB set" row. */
    cstr(p0, SX, Y, "WB gains:", YEL); Y += 13;
    X = wbsel ? SX : SX + 4;                 /* no indent when bracketed, to buy back the [ ] width */
    X = cbr(p0, X, Y, live && MENU[0] == CUR_R, "[", YEL);
    X = cfix(p0, X, Y, wrv, 3, YEL);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_R, "]", YEL); X = cstr(p0, X, Y, ",", YEL);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_G, "[", YEL);
    X = cfix(p0, X, Y, wgv, 3, YEL);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_G, "]", YEL); X = cstr(p0, X, Y, ",", YEL);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_B, "[", YEL);
    X = cfix(p0, X, Y, wbv, 3, YEL);
    cbr(p0, X, Y, live && MENU[0] == CUR_B, "]", YEL); Y += 13;
    if (rec) {
        X = cstr(p0, SX, Y, "FPS: ", CYN);
        X = cbr(p0, X, Y, live && MENU[0] == CUR_FPS, "[", CYN);
        X = cnum(p0, X, Y, (int)MENU[17], CYN);
        cbr(p0, X, Y, live && MENU[0] == CUR_FPS, "]", CYN); Y += 13;
#if RES_SEL
        {   uint32_t rw = MENU[35] ? RES_STD_W : RES_NATIVE_W;
            uint32_t rh = MENU[35] ? RES_STD_H : RES_NATIVE_H;
            if (live && MENU[0] == CUR_RES) {    /* width only when bracketed, so the row fits */
                X = cstr(p0, SX, Y, "Res:[", CYN); X = cnum(p0, X, Y, (int)rw, CYN);
                cstr(p0, X, Y, "]", CYN);
            } else {
                X = cstr(p0, SX, Y, "Res:", CYN); X = cnum(p0, X, Y, (int)rw, CYN);
                X = cstr(p0, X, Y, "x", CYN); cnum(p0, X, Y, (int)rh, CYN);
            }
            Y += 13;
        }
#endif
        X = cstr(p0, SX, Y, "BR: ", CYN);
        X = cbr(p0, X, Y, live && MENU[0] == CUR_BR, "[", CYN);
        X = cstr(p0, X, Y, "x", CYN); X = cnum(p0, X, Y, (int)MENU[24], CYN);
        cbr(p0, X, Y, live && MENU[0] == CUR_BR, "]", CYN); Y += 13;
        /* manual exposure -> reel-end detection can't work (it reads the AE): say so, keep the saved choice */
        X = cstr(p0, SX, Y, (MENU[27] && live && MENU[0] == CUR_AST) ? "ASt:" : "ASt: ", CYN);   /* 13-char fit */
        X = cbr(p0, X, Y, live && MENU[0] == CUR_AST, "[", CYN);
        X = cstr(p0, X, Y, MENU[27] ? "off (M)" : (MENU[22] ? "ON" : "OFF"), CYN);
        cbr(p0, X, Y, live && MENU[0] == CUR_AST, "]", CYN); Y += 13;
        X = cstr(p0, SX, Y, "Qp:", QPC); X = cnum(p0, X, Y, qp, QPC);   /* current(driven) / lowest-this-recording */
        X = cstr(p0, X, Y, "/", QPC);
        { uint32_t m = rd(QPMIN_ADDR);   /* "-" until the frm>15 warmup lets tracking start */
          X = m ? cnum(p0, X, Y, (int)m, QPC) : cstr(p0, X, Y, "-", QPC); }
        X = cstr(p0, X, Y, " f", QPC);       /* floor setting: "-" when off */
        X = cbr(p0, X, Y, live && MENU[0] == CUR_QP, "[", QPC);
        if (MENU[20] >= QPF_MIN && MENU[20] <= QPF_MAX) X = cnum(p0, X, Y, (int)MENU[20], QPC);
        else X = cstr(p0, X, Y, "-", QPC);
        cbr(p0, X, Y, live && MENU[0] == CUR_QP, "]", QPC); Y += 13;
        /* per-frame encoded size (KB): current / max-this-recording. *(ctx+0xd8) = frame bytes. A max
         * far above normal just before a freeze = encoder output-buffer overrun. */
        X = cstr(p0, SX, Y, "Sz:", QPC);
        X = cnum(p0, X, Y, (int)(*(volatile uint32_t *)(ctx + 0xd8u) >> 10), QPC);
        X = cstr(p0, X, Y, "/", QPC); X = cnum(p0, X, Y, (int)(rd(SZMAX_ADDR) >> 10), QPC);
        cstr(p0, X, Y, "K", QPC); Y += 13;
        /* cumulative encoded bytes this recording, in MiB -- does a freeze cluster at a byte boundary? */
        X = cstr(p0, SX, Y, "Cum:", QPC); X = cnum(p0, X, Y, (int)(rd(CUMB_ADDR) >> 20), QPC);
        cstr(p0, X, Y, "M", QPC); Y += 13;
#if AE_DIAG
        if (MENU[27]) { X = cstr(p0, SX, Y, "w:", CYN); X = cnum(p0, X, Y, (int)rd(AE_CUR_EXP), CYN);
                        X = cstr(p0, X, Y, " m:", CYN); cnum(p0, X, Y, (int)rd(AE_MODE), CYN); Y += 13; }
        else
#endif
        { X = cstr(p0, SX, Y, "Gain:", CYN); cnum(p0, X, Y, gn, CYN); Y += 13; }
        X = cstr(p0, SX, Y, "Exp:", CYN);              /* max 12 chars: "Exp:[16666] M" */
        if (live && MENU[0] == CUR_EXP) {
            X = cstr(p0, X, Y, "[", CYN); X = cnum(p0, X, Y, ex, CYN); X = cstr(p0, X, Y, "]", CYN);
            cstr(p0, X, Y, MENU[27] ? " M" : " A", CYN);
        } else { X = cnum(p0, X, Y, ex, CYN); cstr(p0, X, Y, MENU[27] ? "us M" : "us A", CYN); }
        Y += 13;
    } else {
        X = cstr(p0, SX, Y, "Res:", CYN); X = cnum(p0, X, Y, resw, CYN); X = cstr(p0, X, Y, "x", CYN); cnum(p0, X, Y, resh, CYN); Y += 13;
        X = cstr(p0, SX, Y, "Gain:", CYN); cnum(p0, X, Y, gn, CYN); Y += 13;
        X = cstr(p0, SX, Y, "Exp:", CYN); X = cnum(p0, X, Y, ex, CYN); cstr(p0, X, Y, MENU[27] ? "us M" : "us", CYN); Y += 13;
    }
    /* Date LAST in the list (persisted; applied via setdate). Shown in preview + recording. */
    cstr(p0, SX, Y, "Date:", CYN); Y += 13;
    X = dtsel ? SX : SX + 4;                 /* no indent when bracketed */
    X = cbr(p0, X, Y, live && MENU[0] == CUR_YEAR, "[", CYN);
    X = cfix(p0, X, Y, (int)MENU[12], 4, CYN);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_YEAR, "]", CYN); X = cstr(p0, X, Y, "-", CYN);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_MON, "[", CYN);
    X = cfix(p0, X, Y, (int)MENU[13], 2, CYN);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_MON, "]", CYN); X = cstr(p0, X, Y, "-", CYN);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_DAY, "[", CYN);
    X = cfix(p0, X, Y, (int)MENU[14], 2, CYN);
    X = cbr(p0, X, Y, live && MENU[0] == CUR_DAY, "]", CYN); Y += 13;
    if (live) {                                  /* Reset LAST, below Date (only while it can be used) */
        X = cbr(p0, SX, Y, MENU[0] == CUR_RST, "[", WHT);
        X = cstr(p0, X, Y, "Reset", WHT);
        cbr(p0, X, Y, MENU[0] == CUR_RST, "]", WHT);
    }
#endif
}
int osd_main(void *a0, void *a1, void *a2, void *a3) {
#if SCRATCH_INIT
    if (ST[SCRATCH_MAGIC_IDX] != SCRATCH_MAGIC) {
        for (uint32_t i = 0; i < SCRATCH_INIT_WORDS; i++) ST[i] = 0;
        ST[SCRATCH_MAGIC_IDX] = SCRATCH_MAGIC;
    }
#endif
    uint32_t ctx = rd(CTX_ADDR);
    int ctxok = (ctx >= 0x80000000u && ctx < 0xb0000000u);
    uint32_t frm = ctxok ? *(volatile uint32_t *)(ctx + 0xd4u) : 0;
    /* The encoded-frame counter only advances during real recording (ctx alone lingers valid in
     * preview): on each advance refill a short latch, which decays within a few calls once frm stops. */
#if ZOOM_FIX && FRAME_DIAG
    { uint32_t h = rd(BTN_HOLD);
      wr(DG_CALLS, rd(DG_CALLS) + 1u);
      if (h) { if (h > rd(DG_HCUR)) wr(DG_HCUR, h); }
      else if (rd(DG_HCUR)) { wr(DG_HLAST, rd(DG_HCUR)); wr(DG_HCUR, 0); } }
#endif
    int advanced = ctxok && (frm != MENU[7]);
    MENU[7] = frm;
    if (advanced) MENU[10] = REC_LATCH;
    else if (MENU[10]) MENU[10]--;
    int recording = ctxok && (MENU[10] != 0);
    if (recording) {
        if (!MENU[26]) {   /* rising edge = a NEW recording starts -> reset the trackers HERE, so that after
                            * a stop/auto-stop/freeze the last recording's values stay readable on screen */
            MENU[26] = 1;
            wr(QPMIN_ADDR, 0u); wr(SZMAX_ADDR, 0u); wr(CUMB_ADDR, 0u); wr(QPRAW_ADDR, 0u);
            wr(CNT_T_ADDR, 0u); wr(CNT_E_ADDR, 0u); wr(CNT_C_ADDR, 0u); wr(GAPMAX_ADDR, 0u); wr(TICKS_ADDR, 0u);
        }
        volatile uint32_t *cqp = (volatile uint32_t *)(ctx + 0x94u);
        uint32_t q = *cqp;
        wr(QPRAW_ADDR, q);   /* raw driven Qp for the OSD "cur" (freeze photo -> true frozen-frame Qp) */
        /* track lowest raw Qp (pre-clamp) AFTER the startup keyframe warmup (frm>15) -- the first I-frame
         * always dips to ~10 and would mask mid-recording dips. Steady-state min = real anomaly signal. */
        { uint32_t m = rd(QPMIN_ADDR);   /* m==0 = not tracking yet (startup keyframe window) */
          if (frm > 15u && q > 0 && q <= 99u && (m == 0u || q < m)) wr(QPMIN_ADDR, q); }
        uint32_t fsz = *(volatile uint32_t *)(ctx + 0xd8u);           /* per-frame encoded size (bytes) */
        if (frm > 3u && fsz > rd(SZMAX_ADDR)) wr(SZMAX_ADDR, fsz);   /* track max (skip startup keyframe only) */
        if (advanced) wr(CUMB_ADDR, rd(CUMB_ADDR) + fsz);           /* cumulative encoded bytes (once/new frame) */
        /* NO runtime Qp write any more. The real min-Qp floor is now a BUILD-TIME patch of the RC's own
         * clamp constant (0x80241074/78, `max(cap,10)` -> `max(cap,<floor>)`), which bounds the Qp the RC
         * itself computes and stores. Device-proven dead ends: writing ctx+0x94 (the RC overwrites it each
         * frame) and raising the seed bytes ctx+0x91/92/93 (they are the `cap`, an UPPER bound via min()). */
    } else {
        MENU[26] = 0;          /* armed for the next recording's rising edge */
        /* NOTE: deliberately NOT resetting QPMIN/SZMAX/CUMB/QPRAW here any more -- they persist through
         * preview so a post-mortem (auto-stop, stall, freeze) can still be read off the screen.
         * Previously this wiped the evidence the instant we dropped into preview. */
#if 0
        wr(QPMIN_ADDR, 0u);    /* not recording -> reset the min tracker to the UNSET sentinel 0
                                * (0 is never a valid Qp; the OSD shows "-" until tracking starts,
                                * which is clearer than a number that looks like a real reading). */
        wr(SZMAX_ADDR, 0u);    /* reset max frame size for the next recording */
        wr(CUMB_ADDR, 0u);     /* reset cumulative bytes for the next recording */
        wr(QPRAW_ADDR, 0u);    /* reset raw-Qp readout */
        wr(SEED_ADDR, 0u);     /* reset seed readout */
#endif
    }
    load_wb_once();                      /* restore persisted WB at first frame after boot */
    load_date_once();                    /* restore + apply persisted date via D setdate */
    load_fps_once();                     /* restore persisted FPS choice */
#if RES_SEL
    load_res_once();                     /* restore persisted resolution */
#endif
    load_ast_once();                     /* restore persisted reel-end auto-stop choice */
    load_qpf_once();                     /* restore persisted Qp floor (default OFF) */
    load_br_once();                      /* restore persisted bitrate multiplier */
    load_ae_once();                      /* restore persisted manual exposure */
    { uint32_t f = MENU[20]; if (f < QPF_MIN || f > QPF_MAX) f = QPF_STOCK; wr(QPFLOOR_ADDR, f); }
                                         /* OFF -> write the stock 10 so the stub is inert */
    { uint32_t b = MENU[24]; if (!BR_OK(b)) b = BR_DEF; wr(BR_VAL_ADDR, b); }
                                         /* feed the bitrate stub (read at the next record-init) */
                                         /* feed the RC min-Qp stub (live QpF menu value) */
#if FPS_20
    wr(FPS_VAL_ADDR, (MENU[17] == 16) ? 48000u : ((MENU[17] == 18) ? 54000u
                       : ((MENU[17] == 20) ? 60000u : 72000u)));   /* feed the framerate stub (N=fps*3000) */
#else
    wr(FPS_VAL_ADDR, (MENU[17] == 16) ? 48000u : ((MENU[17] == 18) ? 54000u : 72000u));   /* feed the framerate stub (N=fps*3000) */
#endif
#if RES_SEL
    /* Apply the resolution only between recordings: writing encode-mode idx0 mid-capture would
     * desynchronise the encoder. The menu can still change it during REC; it lands here once the
     * recording stops, so the NEXT recording uses it. The stock geometry getter runs unchanged at
     * both sizes; on the stock base the 1600 path does NOT apply the vd crop clamp (that clamp
     * shifted the preview geometry and was the cause of the 1600 preview corruption). */
    if (!recording) {
        uint32_t rw = MENU[35] ? RES_STD_W : RES_NATIVE_W;
        uint32_t rh = MENU[35] ? RES_STD_H : RES_NATIVE_H;
        if (rd(RES_W_ADDR) != rw) wr(RES_W_ADDR, rw);
        if (rd(RES_H_ADDR) != rh) wr(RES_H_ADDR, rh);
    }
#endif
    /* Input gate = the real record flag (movie state 10) as well as the frm-advance latch. Presses are
     * counted by key_cb_hook, so none is lost between osd_main calls. */
#if !SMR_DIAG
    handle_buttons(recording || *(volatile uint8_t *)MOVIE_STATE_ADDR == 10);   /* before stock WB */
#endif
    int r = orig(a0, a1, a2, a3);        /* stock WB writes fixed gains */
    if (WB_OVERRIDE) apply_wb();         /* BISECT: gated -- see WB_OVERRIDE above */
    uint32_t ho = rd(DISP_HANDLE_ADDR);
    if (OSD_DRAW_WHILE_REC || !recording) {   /* FREEZE A/B: no painting at all while recording */
        if (ho) { uint32_t pool = resolve(ho);
                  if (pool >= 0x80000000u && pool < 0xb0000000u) {
#if DIAG_ERASE
                      { uint32_t so = rd(SENT_ADDR);   /* wiped since our last draw, and nobody caught it? */
                        if (recording && so && ((volatile uint8_t *)pool)[so - 1u] != CYN)
                            wr(CNT_E_ADDR, rd(CNT_E_ADDR) + 1u); }
#endif
                      rend_p0((volatile uint8_t *)pool, 1);
                      draw_version((volatile uint8_t *)pool);   /* same pass -> same buffer as the rest
                                                                 * of the OSD, so it cannot flicker out
                                                                 * of phase with it */
                  } }
    }
    return r;
}

/* --- stall warning (top-right border) --- */
#ifndef FW_BUILD
#define FW_BUILD 0       /* set by build.ps1 from -Build, so it can never go stale */
#endif
#define FW_Y 14          /* build tag sits TWO rows ABOVE the warning box (WY 40), so warnings never
                          * overwrite it and it stays readable in every photo, warning or not. */
#define WX 766
#define WY 40
static void draw_warn(volatile uint8_t *p0) {
    cclr(p0, WX - 2, WY - 2, 98, 43, 0);
    cstr(p0, WX, WY, "! REC STALLED", RED);
    cstr(p0, WX, WY + 13, "NO NEW FRAMES", RED);
    cstr(p0, WX, WY + 26, "STOP REC NOW", RED);   /* advice: abort the recording manually */
}
static void clear_warn(volatile uint8_t *p0) { cclr(p0, WX - 2, WY - 2, 98, 43, 0); }
/* Build tag in the top-right corner -- the same box the warnings use, which is otherwise dead space.
 * Costs no rows in the main OSD list and IS visible while recording, which is the point: a HARD FREEZE
 * paints no warning, so the tag stays on screen exactly when someone photographs a frozen device. Any
 * real warning simply overwrites it (warnings matter more, and they are self-identifying anyway).
 * Colour-independent by design -- the "FW" label carries the meaning, not the colour. */
static void draw_version(volatile uint8_t *p0) {
    int X;
#if FRAME_DIAG && ZOOM_FIX
    {   uint32_t t = rd(FA_TYPE), b = FA_PARAMS + (t < 2u ? t : 0u) * 12u;
        cclr(p0, WX - 2, FW_Y + 11, 98, 28, 0);
        X = cstr(p0, WX, FW_Y + 13, "Z:", YEL); X = cnum(p0, X, FW_Y + 13, (int)rd(b), YEL);
        X = cstr(p0, X, FW_Y + 13, " T:", YEL); X = cnum(p0, X, FW_Y + 13, (int)t, YEL);
        X = cstr(p0, X, FW_Y + 13, " c", YEL); cnum(p0, X, FW_Y + 13, (int)(rd(DG_CPT) % 1000u), YEL);
        X = cstr(p0, WX, FW_Y + 26, "X", YEL); X = cnum(p0, X, FW_Y + 26, (int)rd(b + 4u), YEL);
        X = cstr(p0, X, FW_Y + 26, " Y", YEL); X = cnum(p0, X, FW_Y + 26, (int)rd(b + 8u), YEL);
        X = cstr(p0, X, FW_Y + 26, " h", YEL); cnum(p0, X, FW_Y + 26, (int)(rd(DG_HLAST) % 100u), YEL);
    }
#endif
    cclr(p0, WX - 2, FW_Y - 2, 98, DIAG_ERASE ? 28 : 15, 0);   /* 2 lines while diagnosing */
    X = cstr(p0, WX, FW_Y, "FW ", YEL);   /* YEL = informative (same as "WB gains"); RED is reserved
                                           * for warnings, so the tag must not read as an alert. */
    X = cnum(p0, X, FW_Y, FW_BUILD, YEL);
#if DIAG_ERASE
    X = cstr(p0, X, FW_Y, " G", YEL); cnum(p0, X, FW_Y, (int)(rd(GAPMAX_ADDR) % 100u), YEL);
    X = cstr(p0, WX, FW_Y + 13, "T", YEL);  X = cnum(p0, X, FW_Y + 13, (int)(rd(CNT_T_ADDR) % 100u), YEL);
    X = cstr(p0, X, FW_Y + 13, " E", YEL);  X = cnum(p0, X, FW_Y + 13, (int)(rd(CNT_E_ADDR) % 100u), YEL);
    X = cstr(p0, X, FW_Y + 13, " C", YEL);  cnum(p0, X, FW_Y + 13, (int)(rd(CNT_C_ADDR) % 100u), YEL);
#endif
}
/* reel-end (blank-frame) warning -- shown before the auto-stop fires */
static void draw_blank_warn(volatile uint8_t *p0, uint32_t n) {
    int X;
    cclr(p0, WX - 2, WY - 2, 98, 43, 0);
    cstr(p0, WX, WY, "BLANK FRAMES", RED);
    X = cstr(p0, WX, WY + 13, "BLK ", RED);      /* live blank-run count: how close to the auto-stop */
    X = cnum(p0, X, WY + 13, (int)n, RED);
    cstr(p0, X, WY + 13, "/20", RED);
    cstr(p0, WX, WY + 26, "STOPPING REC", RED);
}
/* Painted IMMEDIATELY BEFORE FULL_STOP. FULL_STOP's encoder-finalise can BLOCK the OnTimer/UI task --
 * builds 217/218 hung the device exactly that way on the card-stall path (hence the build-220 revert to
 * the non-blocking motor lever); the reel-end path still calls it. A successful stop overwrites this with
 * the "AUTO-STOPPED / FILE SAVED" message, so **"STOP CALLED!" left frozen on screen == hung inside
 * FULL_STOP**, whereas a frozen "BLK n/20" means we never reached the call (ordinary freeze). */
static void draw_stop_called(volatile uint8_t *p0, uint32_t reason) {
    cclr(p0, WX - 2, WY - 2, 98, 43, 0);
    cstr(p0, WX, WY, (reason == 2u) ? "REC STALLED" : "BLANK FRAMES", RED);
    cstr(p0, WX, WY + 13, "STOP CALLED!", RED);
    cstr(p0, WX, WY + 26, "FINALISING..", RED);
}
/* persistent post-stop message (preview) -- what an away user sees on return. reason: 1=reel end, 2=stall */
static void draw_reelend_done(volatile uint8_t *p0, uint32_t reason) {
    cclr(p0, WX - 2, WY - 2, 98, 43, 0);
    cstr(p0, WX, WY, (reason == 2u) ? "REC STALLED" : "REEL ENDED", RED);
    cstr(p0, WX, WY + 13, "AUTO-STOPPED", RED);
    cstr(p0, WX, WY + 26, "FILE SAVED", RED);
}
/* THE clean full-stop (build 216, confirmed): stops encoder + saves file + stops motor (0x114a88(26))
 * + St=8 (preview) + UI teardown -- exactly what a real OK/Back does, landing back in preview. */
#ifndef FULL_STOP_ADDR
#define FULL_STOP_ADDR 0x801203a0u
#endif
#define FULL_STOP() (((void (*)(void))FULL_STOP_ADDR)())

/* Card-stall warning. Fires when the encoded-frame counter freezes while the encoder ctx is valid.
 * TWO ways to reach a frozen counter: (1) a real card stall mid-recording (motor running, NO button
 * pressed), or (2) the user STOPPED it (OK/Back) and it finalized into preview. We discriminate on
 * the button, not on a record-active flag: OK(0x800)/Back(0x20) in recording ALWAYS mean "stop"
 * (our WB menu only uses arrows/±), so seeing one marks the following freeze as a clean exit and we
 * suppress the warning. The marker clears when the next recording advances frames. This kills the
 * old "REC STALLED bleeds into preview" false positive without any RE of the record-active flag. */
/* COMPOSE-BLIT REPAINT (build 268). Build 267 showed the REC-dot wipe does NOT happen inside the stock
 * OnTimer (E >> T). Next candidate: the UI's canvas->O1 blit, OSD_Compose 0x8010bc38 -> blit 0x8010c164,
 * called from exactly one jal @0x8010bc70 (fires ~12x/s while recording). We redirect that jal to
 * wrap_compose, which runs the real blit and then this. Tried in July (build 134) while we were drawing to
 * the WRONG buffer (pool+0x65400); never tested against the steady buffer we use now. Repaint only when the
 * sentinel shows a wipe, so the extra drawing is rare. C counts catches here. */
__asm__(
    ".set noreorder\n"
    ".globl wrap_compose\n"
    "wrap_compose:\n"
    "  addiu $sp,$sp,-16\n"
    "  sw    $ra,0($sp)\n"
    COMPOSE_LOAD_ASM
    "  jalr  $t9\n"   /* the real canvas->O1 blit (a0-a3 untouched) */
    "  nop\n"
    "  sw    $v0,4($sp)\n"   /* keep the blit's return value -- July's version lost it */
    "  jal   osd_after\n"
    "  nop\n"
    "  lw    $v0,4($sp)\n"
    "  lw    $ra,0($sp)\n"
    "  addiu $sp,$sp,16\n"
    "  jr    $ra\n"
    "  nop\n"
    ".set reorder\n"
);
void osd_after(void) {
    if (*(volatile uint8_t *)MOVIE_STATE_ADDR != 10) return;          /* recording only */
    uint32_t ho = rd(DISP_HANDLE_ADDR); if (!ho) return;
    uint32_t pool = resolve(ho); if (pool < 0x80000000u || pool >= 0xb0000000u) return;
    volatile uint8_t *p0 = (volatile uint8_t *)pool;
    uint32_t so = rd(SENT_ADDR);
    if (so && p0[so - 1u] != CYN) {
#if DIAG_ERASE
        wr(CNT_C_ADDR, rd(CNT_C_ADDR) + 1u);
#endif
        rend_p0(p0, 0); draw_version(p0);   /* THE FIX: repaint straight after the blit that wiped us */
    }
}
void after_ontimer(void) {
    volatile uint8_t *p0 = 0;
    uint32_t ho = rd(DISP_HANDLE_ADDR);
    if (ho) { uint32_t pool = resolve(ho); if (pool >= 0x80000000u && pool < 0xb0000000u) p0 = (volatile uint8_t *)pool; }
    /* record-state flag: movie state 0x80e0a624 == 10 = actively recording, 8 = preview. This is the
     * true record flag (replaces the old ctx-lingers + button clean-exit hack) -> warning only in rec. */
    int recording = (*(volatile uint8_t *)MOVIE_STATE_ADDR == 10);
    uint32_t ctx = rd(CTX_ADDR);
    int ctxok = (ctx >= 0x80000000u && ctx < 0xb0000000u);
    int show_stall = 0, show_blank = 0;
#if ZOOM_FIX
#if FRAME_DIAG
    wr(DG_CPT, rd(DG_CALLS)); wr(DG_CALLS, 0);
#endif
    zoom_fix_tick(recording);
#endif
    if (recording && ctxok) {
        wr(BLK_DONE, 0);   /* active recording -> clear any stale "REEL ENDED" message */
        uint32_t frm = *(volatile uint32_t *)(ctx + 0xd4u);
#if DIAG_ERASE
        wr(TICKS_ADDR, rd(TICKS_ADDR) + 1u);                     /* margin diag: ticks this recording */
#endif
        if (frm != ST[0]) {   /* NEW encoded frame: update reel-end detector + reset stall counter */
#if DIAG_ERASE
            if (frm > 10u && ST[1] > rd(GAPMAX_ADDR)) wr(GAPMAX_ADDR, ST[1]);   /* biggest recovered gap */
#endif
            ST[0] = frm; ST[1] = 0; ST[4] = 0;
            uint32_t exp = rd(EXP_ADDR);
            if (MENU[27] || MENU[34]) {          /* manual exposure, or AE still settling after it: the AE */
                wr(BLK_COUNT, 0);                /* value means nothing -> hold the blank run at zero */
                if (!MENU[27]) MENU[34]--;
            }
            else if (exp >= ARM_EXP) { wr(BLK_ARMED, 1); wr(BLK_COUNT, 0); }              /* real footage */
            else if (exp < BLANK_EXP) { if (rd(BLK_ARMED)) wr(BLK_COUNT, rd(BLK_COUNT) + 1); }  /* blank */
            else wr(BLK_COUNT, 0);                                                   /* mid-range: reset run */
        } else {              /* CARD-STALL: counter frozen. Warn (CARD SLOW) at STALL_THRESH, then clean
                               * FULL_STOP at MOTOR_STOP_THRESH. A soft stall = card ALIVE but slow, so once
                               * we stop feeding frames the write queue drains and the finalize succeeds ->
                               * clean saved file + usable device (vs the old motor lever = power-cycle). The
                               * separate HARD freeze is an encoder crash, not this path (that one has NO
                               * warning + kills OnTimer, so it never gets here). BLK_DONE=2 = stall message. */
            ST[1]++;
            if (ST[1] >= STALL_THRESH) show_stall = 1;
            if (ST[1] >= MOTOR_STOP_THRESH && !ST[4]) {
                ST[4] = 1; wr(BLK_DONE, 2);
                if (p0) draw_stop_called(p0, 2u);   /* mark BEFORE the call (it can block) */
                FULL_STOP(); return;
            }
        }
        /* reel-end warning + auto-stop (persistent count, checked every tick so the warning is steady).
         * Gated on the auto-stop menu toggle (MENU[22]): OFF = no reel-end warning + no auto-stop, for
         * faded/thin film whose bright, low-exposure frames look like "no film" to the detector. The
         * CARD-STALL path above stays ALWAYS on (it keys off the write buffer, not exposure, so faded
         * film never trips it, and it's a genuine crash/overrun safety stop). */
        /* Manual exposure: the AE value the detector reads no longer tracks what the
         * sensor sees -> reel-end detection off (stall guard unaffected). */
        if (MENU[22] && !MENU[27] && rd(BLK_ARMED) && rd(BLK_COUNT) >= BLANK_WARN) show_blank = 1;
        if (MENU[22] && !MENU[27] && rd(BLK_ARMED) && rd(BLK_COUNT) >= BLANK_STOP && !ST[6]) {
            ST[6] = 1; ST[7]++; wr(BLK_DONE, 1);
            if (p0) draw_stop_called(p0, 1u);   /* mark BEFORE the call (it can block) */
            FULL_STOP(); return;                /* BLK_DONE persists the result message in preview */
        }
    } else {
        ST[0] = 0xFFFFFFFFu; ST[1] = 0; ST[4] = 0; ST[6] = 0;
        wr(BLK_ARMED, 0); wr(BLK_COUNT, 0);   /* fresh detector each recording (disarmed until footage) */
    }
    /* FREEZE A/B: zero drawing while recording. The auto-stop LOGIC above still runs -- reel-end and
     * card-stall still fire FULL_STOP and save the file -- only the on-screen warning is suppressed.
     * The post-stop "REEL ENDED / CARD STALLED" message still paints in preview, where it matters. */
    if (!OSD_DRAW_WHILE_REC && recording) return;
    if (show_blank) { if (p0) draw_blank_warn(p0, rd(BLK_COUNT)); ST[3] = 1; }
    else if (show_stall) { if (p0) draw_warn(p0); ST[3] = 1; }
    else if (!recording && rd(BLK_DONE)) { if (p0) draw_reelend_done(p0, rd(BLK_DONE)); ST[3] = 1; }   /* persist post-stop */
    else if (ST[3]) { if (p0) clear_warn(p0); ST[3] = 0; }
    /* ERASE CATCHER: we run straight after the stock OnTimer (which blinks the REC icon). If it just
     * wiped our OSD, repaint NOW instead of waiting up to a frame for osd_main. No clear -- the area is
     * already blank, and clearing could cut into a concurrent osd_main draw. */
    /* SECOND wipe source -- keep this repaint in the release. Build 268 counted ~1 wipe/min landing INSIDE
     * the stock OnTimer (T13 vs E1 over ~1500 frames: OnTimer at ~2.5 Hz beat osd_main at 30 Hz nearly every
     * time, which is only possible if the wipe happens synchronously in the handler we run straight after).
     * The compose-blit repaint never sees these. Without this they return as a ~once-a-minute blink. */
    /* SMR diagnostic build: keep the page live in OnTimer too, so the frozen-frame state (and any
     * queue/ring drain after the encoder stops) is still on screen after osd_main stops being called. */
#if SMR_DIAG
    if (recording && p0) { rend_p0(p0, 1); draw_version(p0); }
#endif
    if (recording && p0) {
        uint32_t so = rd(SENT_ADDR);
        if (so && p0[so - 1u] != CYN) {
#if DIAG_ERASE
            wr(CNT_T_ADDR, rd(CNT_T_ADDR) + 1u);
#endif
            rend_p0(p0, 0); draw_version(p0);
        }
    }
}

__asm__(
    ".set noreorder\n"
    ".globl my_ontimer\n"
    "my_ontimer:\n"
    "  addiu $sp,$sp,-8\n"
    "  sw    $ra,4($sp)\n"
    "  jal   ontimer_tramp\n"
    "  nop\n"
    "  sw    $v0,0($sp)\n"
    "  jal   after_ontimer\n"
    "  nop\n"
    "  lw    $v0,0($sp)\n"
    "  lw    $ra,4($sp)\n"
    "  addiu $sp,$sp,8\n"
    "  jr    $ra\n"
    "  nop\n"
    "ontimer_tramp:\n"
    "  addiu $sp,$sp,-" ONTIMER_FRAME_ASM "\n"
    ONTIMER_PRE_ASM
    "  j     " ONTIMER_RET_ASM "\n" /* direct j: never jump via $k0/$k1 */
    "  nop\n"
    ".set reorder\n"
);
