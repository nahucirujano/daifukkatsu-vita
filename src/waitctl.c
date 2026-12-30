// WAIT CONTROL: the slowdowns of the arcade. The game itself asks for them in two ways, and the iPhone version does none:
//  1. by the work of each step (waitctl_core.h, waitarc.h): the arcade version 1.5 adds up what it did, each thing with its cost in
//     microseconds (blended pictures, pieces of picture, tests of collision, enemies, bullets erased...), and when a step takes more than
//     one refresh it is held. Function and numbers are the ones of the PC release, which has the arcade's; here the same things are counted
//     at the same places of the HD version, which keeps the names. (Build 5a used the formula of the SD iPhone version. It adds up the
//     area of the pictures, even out of the screen, and slowed down where there was nothing to slow.)
//  2. the slow motion of a boss or mid-boss that is destroyed, of a final attack of Stage 5 and of the scene before the last bosses
//     (SoftSyncWait): the HD computes it and never uses it.
// Here the picture stays and the next step starts later: the screen goes on at 60 Hz, and the sound does not stop.
#include <psp2/kernel/processmgr.h>
#include <psp2/display.h>
#include <string.h>
#include <stdio.h>
#include "ds.h"
#include "waitctl_core.h"
#include "waittab.h"
#define IMPL __attribute__((pcs("aapcs")))
#define PTR(a) (*(volatile uint32_t *)G(a))

#define G16(a) (*(volatile uint16_t *)G(a))

#define A_LOOP      (0x929bbc + 0x64)  // GameManager: loop, 0 or 1
#define A_NEXTSTAGE (0x53f170 + 0x28)  // _g_Comp: stage that comes after the results
#define A_WAIT      0x3e83b4           // _g_wait: refreshes that the step should last (SoftSyncWait, 0x63b34): 1, or 2 in the slow motions
#define A_STAGE     (0x929bbc + 0x5c)  // GameManager: stage, 0 to 4, 5 the last bosses
#define A_ROUTE     (0x929bbc + 0x184) // hidden route
#define A_BULWORK   0x855fbc           // g_lpBulWork; at +0x27108, bullets on the screen
#define A_ENECOUNT  0x8d1ac0           // g_Enemy_Count: enemies that moved in the step
#define A_SPREC     0x3e839c           // -> their records
#define A_CHARS     0x3e83a8           // -> table of pictures {page, u, v, width, height, number}, in pixels of the HD version
#define A_DIFFIC    0x651bd8           // _g_opdiffic
extern int bul_limit(void), ov_wait_control(void), pad_in_play(void), pad_run_active(void);

static volatile int g_scene; static int g_ready;
static uint32_t g_n[WC_KINDS], g_lost; static int g_pos, g_attack;
uintptr_t wc_o_getwork, wc_o_movecheck, wc_o_enmei, wc_o_nextround, wc_o_musicstop, wc_o_shot, wc_o_spmove;

// ---- where the scene changes ----
static const int8_t g_travel[6] = {4, 15, 27, 42, 56, 82};   // by the stage that comes (CompleteInit and CompleteMain)
static void travel(void) { uint32_t s = (uint32_t)G32(A_NEXTSTAGE); if (s < 6) g_scene = g_travel[s]; g_pos = 0; g_attack = 0; }

#define SLOT 5                                                         // words of each entry stub
#define STUB_OFF 1024                                                  // in the hook area (pad.c uses the beginning)
extern uintptr_t g_hook_area;
#define N_ENTRY (sizeof wc_entry / sizeof wc_entry[0])
// Attacks whose number the arcade keeps (it stays until another one begins): bosses of Stages 2, 3 and 5 and Taisabachi. In Stage 2,
// 6 is not an attack but the things that the boss throws (B2TamaMain).
static const struct { uint32_t at; uint8_t no; } g_attacks[] = {{0x1cf688, 0xf}, {0x1cf4e0, 0x10}, {0x1cf200, 0x11}, {0x1ceed0, 0x12}, {0x1d0af8, 0x14}, {0x1d0968, 0x15}, {0x1d0770, 0x16}, {0x1d0568, 0x17},
  {0x1f27d4, 0x1e}, {0x1f21dc, 0x18}, {0x1f24a4, 0x18}, {0x1f2690, 0x18}, {0x1f29dc, 0x18}, {0x1f2b4c, 0x18}, {0x1f2e10, 0x18}, {0x1f3090, 0x18}, {0x1f3284, 0x18}, {0x1f39b4, 0x18}, {0x1f3bd4, 0x18}, {0x1f3db0, 0x18},
  {0x1f3f7c, 0x18}, {0x1f40b8, 0x18}, {0x1f426c, 0x18},
  {0x117800, 1}, {0x11875c, 1}, {0x117058, 2}, {0x117f90, 2}, {0x117370, 4}, {0x1182c4, 4}, {0x116d88, 5}, {0x117cc4, 5}, {0x123840, 6},
  {0x1459c0, 7}, {0x146524, 7}, {0x145408, 8}, {0x145efc, 8}, {0x1456ac, 13}, {0x1461a0, 13}};
#define N_ATT (sizeof g_attacks / sizeof g_attacks[0])
__attribute__((used)) uint32_t wc_entry_c(uint32_t a0, uint32_t k) {   // returns where the function goes on
  if (k >= N_ENTRY) { g_attack = g_attacks[k - N_ENTRY].no; }
  if (k < sizeof wc_entry / sizeof wc_entry[0]) {
    int s = wc_entry[k].scene; if (s < 0) s = a0 - 1 < 3 ? wc_entry[k].by[a0 - 1] : 0;
    if (s) g_scene = s;
  }
  return (uint32_t)(g_hook_area + STUB_OFF + 4 * SLOT * k + 12);
}
__attribute__((used)) void wc_call_c(uint32_t ret, uint32_t lr, const int32_t *r8) {
  uint32_t at = GAMEADDR(lr) - 4; const int32_t *w = (const int32_t *)ret;
  if (at == 0x2786c || at == 0x29230) { travel(); return; }            // CompleteInit and CompleteMain: the results, and then the next stage
  if (at == 0x29734) { g_scene = 1; return; }                          // CompleteMain: to the second loop
  for (unsigned i = 0; i < sizeof wc_call / sizeof wc_call[0]; i++) if (wc_call[i].at == at) {
    int ok = 0;
    switch (wc_call[i].cond) {   // w: work of the attack (3 = step, 4 = wait)
      case WK_FIRST: ok = w && w[3] == 0; break;
      case WK_PLACE: ok = ret != 0; break;                             // the boss got to its place (only asked in the first step)
      case WK_FLAG:  ok = w && w[3] == 0 && r8 && r8[0xa34 / 4] != 0; break;
      case WK_COUNT: ok = w && w[3] == 0 && w[4] <= 1; break;
      case WK_DEAD:  ok = ret == 0; break;
    }
    if (ok) g_scene = wc_call[i].scene;
    return;
  }
}
// ---- what is counted ----
// The instruction of each place goes to the stub, after the count. The kinds W_ (thousands in a step) are added in the stub itself.
enum { P_PIECE = WC_KINDS, P_PIECE2, P_CHARS, P_BLEND, P_EFFECT, P_STAR, P_GUN, P_ERASED, P_TILE, P_CAP };
static const struct { uint32_t at, word; uint8_t what, arg; } g_places[] = {
  {0xa464, 0xe2833001, P_PIECE, 0}, {0xa134, 0xe2833001, P_PIECE2, 0}, {0x9e60, 0xe2833001, P_TILE, 0},                                   // _CVSpMove, _CVSpMoveForData, _CVSpDrawBg
  {0x1fe5e4, 0xe92d40f0, P_CHARS, 0},                                                                       // CharCodeSet: a table of pictures is loaded
  {0x1ecb0, 0xe15c0003, P_CAP, 0},                                                                         // Shot2: over the limit there are no more (density.c)
  {0x9700, 0xe59ec000, P_BLEND, 0},                                                                         // _CVSpBlendParam
  {0x1fb4c, 0xe30f1fff, W_CLEAR, 0}, {0x1b284, 0xe5941090, W_NUMBER, 0},                                    // BulletClear_Main, BuiTokutenNumDisp_Original
  {0xe0fd0, 0xe5943010, P_EFFECT, 0},                                                                       // LeviMain
  {0x1d758, 0xe5943030, P_STAR, W_STAR_S}, {0x1bee4, 0xe5943030, P_STAR, W_STAR_S}, {0x1da9c, 0xe5943030, P_STAR, W_STAR_L}, {0x1bc60, 0xe5943030, P_STAR, W_STAR_L},   // Bui_Ku_S, _S_La, _L, _L_La
  {0x37bd0, 0xe3a03000, P_GUN, 0},                                                                          // EnemyPrg
  {0x2007d8, 0xe5943040, W_C_BULLET, 0}, {0x2009f0, 0xe2840038, W_C_BULLET, 0}, {0x200898, 0xe58d3010, P_ERASED, 0},   // OnBullet, InBuzzField
  {0x201388, 0xe594203c, W_C_PLAYER, 0}, {0x2014a8, 0xe5943038, W_C_SHOTS, 0}, {0x202550, 0xe2801018, W_C_BEAM, 0},    // Collision
  {0x200584, 0xe5943038, W_C_ENEMY, 0}, {0x200294, 0xe5943038, W_C_SHOT, 0}, {0x1ff5f0, 0xe5943038, W_C_LASER, 0},     // OnEneGroup, OnMyShot, OnRecoLaser
  {0x1ff2e4, 0xe5943038, W_C_AURA, 0}, {0x1ff12c, 0xe5943038, W_C_BEE, 0}};                                 // OnLaserAura, OnHachiCheck
#define N_PLACES (sizeof g_places / sizeof g_places[0])
static uint32_t g_back[N_PLACES];                                     // where each stub goes on after the call
#define STUB2 (STUB_OFF + 4 * SLOT * (N_ENTRY + N_ATT))
#define A_CHARNO0 8863                                                 // pictures of the numbers that the arcade counts apart (48)
static uint8_t g_piece[40960];                                         // pieces of each picture, by its number (0: not known)
static uint8_t g_cell[40960]; static uint32_t g_cells; static int g_lastcell;   // cells of each one, + 1; of the step; of the last one
static uint8_t g_out[5008], g_last;                                    // pictures out of the screen in this step; pieces of the last one
static int pieces(int u, int v, int w, int h) { int y = (256 - v - h) & 31, x = u & 31; return 1 + !!x + !!y + (x && y); }
static int in_screen(int32_t x, int32_t y) { return x >= 0 && x <= 0xf00000 && y >= 0 && y <= 0x1400000; }
static void chars_c(uint32_t from, uint32_t bytes) {                   // CharCodeSet(table, bytes)
  uint32_t at = GAMEADDR(from), n = bytes / 12; const uint16_t *r = (const uint16_t *)(uintptr_t)from;
  for (unsigned t = 0; t < sizeof wc_piece_tab / sizeof wc_piece_tab[0]; t++) if (at == wc_piece_tab[t].at) {
    if (n > wc_piece_tab[t].n) n = wc_piece_tab[t].n;
    for (uint32_t i = 0; i < n; i++) { uint32_t k = wc_piece_tab[t].first + i, no = r[6 * i + 5]; if (no < sizeof g_piece) { g_piece[no] = 1 << (wc_piece[k >> 4] >> (2 * (k & 15)) & 3); g_cell[no] = wc_cell[k] + 1; } }
    return;
  }
  dslog("[warning] wait control: table of pictures not known (game+%#x)", (unsigned)at);
}
static uint32_t rec_no(uint32_t rec) { uint32_t i = (rec - (uint32_t)PTR(A_SPREC)) / 76; return i < sizeof g_out ? i : sizeof g_out - 1; }
__attribute__((used)) uint32_t wc_count_c(uint32_t k, const uint32_t *r) {   // r: registers 0 to 11, lr, r12 and the stack. Returns where to go on
  switch (g_places[k].what) {
    case P_PIECE: { uint32_t no = r[8], n = no < sizeof g_piece ? g_piece[no] : 0; if (!n) n = 2; g_n[W_PIECE] += g_last = n; g_cells += (uint32_t)(g_lastcell = no < sizeof g_cell && g_cell[no] ? g_cell[no] - 1 : 2); g_out[rec_no(r[4])] = 0; if (no - A_CHARNO0 < 48) g_n[W_DIGIT]++; break; }
    case P_PIECE2: { const uint32_t *q = (const uint32_t *)(uintptr_t)r[4]; const float *w = (const float *)q; int u = (int)q[6] / 2, v = (int)q[7] / 2, a = (int)w[8] / 2, b = (int)w[9] / 2; g_n[W_PIECE] += pieces(u, v, a, b); g_cells += wc_cells(u, v, a, b); g_out[rec_no(r[4])] = 0; break; }
    case P_TILE: g_n[W_PIECE]++; g_cells++; g_out[rec_no(r[4])] = 0; break;                                // a tile of the background, 32x32
    case P_CAP: if ((int32_t)r[13] >= (int32_t)r[3]) g_lost++; break;                                      // r12: bullets; r3: the limit
    case P_CHARS: chars_c(r[0], r[1]); break;
    case P_BLEND: if (!g_out[rec_no(r[0])]) g_n[W_BLEND]++; break;
    case P_EFFECT: { const int32_t *q = (const int32_t *)(uintptr_t)r[4]; g_n[in_screen(q[4], q[5]) ? W_EFFECT : W_EFFECT_OUT]++; break; }
    case P_STAR: { const int32_t *q = (const int32_t *)(uintptr_t)r[4]; if (in_screen(q[0x54 / 4], q[0x58 / 4])) g_n[g_places[k].arg]++; break; }
    case P_GUN: if (((const uint32_t *)(uintptr_t)r[0])[1] == 96) g_n[W_GUNSITE]++; break;            // GunSite (82 in the arcade version)
    case P_ERASED: if (r[14] <= 1) g_n[W_ERASED]++; break;   // [sp]: way of the hit - 4
  }
  return g_back[k];
}
// Objset: the iPhone versions ask for the picture even out of the screen; the arcade does not, nor counts its blending.
__attribute__((used)) uint32_t wc_objset_c(uint32_t no, uint32_t y, uint32_t x, uint32_t pri) {
  uint32_t rec = ((IMPL uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))wc_o_spmove)(no, y, x, pri); if (!rec) return 0;
  const uint16_t *c = (const uint16_t *)(uintptr_t)PTR(A_CHARS) + 6 * no; int w = c[3] / 2, h = c[4] / 2, px = (int16_t)x, py = (int16_t)y;
  if (px - w > 240 || px + w < 0 || py - h > 320 || py + h < 0) { g_out[rec_no(rec)] = 1; g_n[W_PIECE] -= g_last; g_cells -= (uint32_t)g_lastcell; if (no - A_CHARNO0 < 48) g_n[W_DIGIT]--; }
  return rec;
}

// wc_th_entry: a function of the game was entered (r12 = its number); every register is kept.
// wc_th_*: a call of the game, made here, and then looked at.
// wc_th_count: a place where the arcade version counts something (r12 = its number); every register and the flags are kept.
// wc_th_objset: Objset asks for a picture.
#define CALL_TH(name, orig) ".global " name "\n .type " name ", %function\n " name ":\n  push {r4, lr}\n  ldr r12, =" orig "\n  ldr r12, [r12]\n  blx r12\n" \
  "  push {r0-r3}\n  ldr r1, [sp, #20]\n  mov r2, r8\n  mov r4, sp\n  bic sp, sp, #7\n  ldr r12, =wc_call_c\n  blx r12\n  mov sp, r4\n  pop {r0-r3}\n  pop {r4, pc}\n .ltorg\n"
__asm__(".arm\n .align 2\n .global wc_th_entry\n .type wc_th_entry, %function\n wc_th_entry:\n  push {r0-r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n  mov r1, r12\n"
        "  ldr r12, =wc_entry_c\n  blx r12\n  mov r12, r0\n  mov sp, r4\n  pop {r0-r4, lr}\n  bx r12\n .ltorg\n"
        CALL_TH("wc_th_getwork", "wc_o_getwork") CALL_TH("wc_th_movecheck", "wc_o_movecheck") CALL_TH("wc_th_enmei", "wc_o_enmei")
        CALL_TH("wc_th_nextround", "wc_o_nextround") CALL_TH("wc_th_musicstop", "wc_o_musicstop") CALL_TH("wc_th_shot", "wc_o_shot")
        ".global wc_th_count\n .type wc_th_count, %function\n wc_th_count:\n  push {r0-r11, lr}\n  mrs r5, apsr\n  mov r4, sp\n  bic sp, sp, #7\n  mov r0, r12\n  mov r1, r4\n"
        "  ldr r12, =wc_count_c\n  blx r12\n  mov r12, r0\n  mov sp, r4\n  msr apsr_nzcvq, r5\n  pop {r0-r11, lr}\n  bx r12\n .ltorg\n"
        ".global wc_th_objset\n .type wc_th_objset, %function\n wc_th_objset:\n  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n  ldr r12, =wc_objset_c\n  blx r12\n  mov sp, r4\n  pop {r4, pc}\n .ltorg\n .thumb\n");
void wc_th_entry(void), wc_th_getwork(void), wc_th_movecheck(void), wc_th_enmei(void), wc_th_nextround(void), wc_th_musicstop(void), wc_th_shot(void), wc_th_count(void), wc_th_objset(void);

static uint32_t branch(uint32_t op, uintptr_t from, uintptr_t to) { return op | (((uint32_t)(to - (from + 8)) >> 2) & 0xffffff); }
void waitctl_patch_code(int (*hook_bl)(uint32_t, uint32_t, void *)) {   // pad.c, before the caches are flushed
  int bad = 0;
  wc_o_getwork = G(0x305b4); wc_o_movecheck = G(0x306b0); wc_o_enmei = G(0x3696c); wc_o_nextround = G(0x5936c); wc_o_musicstop = G(0xee324); wc_o_shot = G(0x595ec);
  for (unsigned i = 0; i < sizeof wc_entry / sizeof wc_entry[0]; i++) {
    uint32_t *p = (uint32_t *)G(wc_entry[i].at), *t = (uint32_t *)(g_hook_area + STUB_OFF) + SLOT * i;
    if (p[0] != wc_entry[i].word) { bad++; dslog("[warning] wait control: unexpected code at game+%#x (%08x)", (unsigned)wc_entry[i].at, (unsigned)p[0]); continue; }
    t[0] = 0xe300c000u | i;                                            // movw r12, #i
    t[1] = 0xe51ff004; t[2] = (uint32_t)(uintptr_t)wc_th_entry;        // ldr pc, [pc, #-4]
    t[3] = p[0]; t[4] = branch(0xea000000u, (uintptr_t)&t[4], (uintptr_t)&p[1]);
    p[0] = branch(0xea000000u, (uintptr_t)p, (uintptr_t)t);
  }
  for (unsigned i = 0; i < N_ATT; i++) {                               // (all of them begin with the same instruction)
    uint32_t k = N_ENTRY + i, *p = (uint32_t *)G(g_attacks[i].at), *t = (uint32_t *)(g_hook_area + STUB_OFF) + SLOT * k;
    if (p[0] != 0xe92d40f0) { bad++; dslog("[warning] wait control: unexpected code at game+%#x (%08x)", (unsigned)g_attacks[i].at, (unsigned)p[0]); continue; }
    t[0] = 0xe300c000u | k; t[1] = 0xe51ff004; t[2] = (uint32_t)(uintptr_t)wc_th_entry; t[3] = p[0]; t[4] = branch(0xea000000u, (uintptr_t)&t[4], (uintptr_t)&p[1]);
    p[0] = branch(0xea000000u, (uintptr_t)p, (uintptr_t)t);
  }
  static void (*const th[3])(void) = {wc_th_getwork, wc_th_movecheck, wc_th_enmei}; static const uint32_t of[3] = {0x305b4, 0x306b0, 0x3696c};
  for (unsigned i = 0; i < sizeof wc_call / sizeof wc_call[0]; i++) bad += !hook_bl(wc_call[i].at, of[wc_call[i].of], th[wc_call[i].of]);
  bad += !hook_bl(0x29230, 0xee324, wc_th_musicstop); bad += !hook_bl(0x29734, 0x5936c, wc_th_nextround); bad += !hook_bl(0x2786c, 0x595ec, wc_th_shot);
  uint32_t *t = (uint32_t *)(g_hook_area + STUB2), *const end = (uint32_t *)(g_hook_area + 4096);
  for (unsigned i = 0; i < N_PLACES; i++) {
    uint32_t *p = (uint32_t *)G(g_places[i].at), *at = t, v = (uint32_t)(uintptr_t)&g_n[g_places[i].what];
    if (p[0] != g_places[i].word || t + 10 > end) { bad++; dslog("[warning] wait control: unexpected code at game+%#x (%08x)", (unsigned)g_places[i].at, (unsigned)p[0]); continue; }
    if (g_places[i].what < WC_KINDS) {
      *t++ = 0xe92d1001;                                               // push {r0, r12}; r12 = the counter; add 1 (the flags do not change)
      *t++ = 0xe300c000u | (v << 4 & 0xf0000) | (v & 0xfff); *t++ = 0xe340c000u | (v >> 12 & 0xf0000) | (v >> 16 & 0xfff);
      *t++ = 0xe59c0000; *t++ = 0xe2800001; *t++ = 0xe58c0000; *t++ = 0xe8bd1001;
    } else {
      *t++ = 0xe52dc004;                                               // push {r12}
      *t++ = 0xe300c000u | i; *t++ = 0xe51ff004; *t++ = (uint32_t)(uintptr_t)wc_th_count; g_back[i] = (uint32_t)(uintptr_t)t;
      *t++ = 0xe49dc004;                                               // pop {r12}
    }
    *t++ = p[0]; *t = branch(0xea000000u, (uintptr_t)t, (uintptr_t)&p[1]); t++;
    p[0] = branch(0xea000000u, (uintptr_t)p, (uintptr_t)at);
  }
  wc_o_spmove = G(0xa2e0); bad += !hook_bl(0x204924, 0xa2e0, wc_th_objset);
  g_ready = !bad;      // with a place missing the scene would be wrong: better none
  dslog("wait control: arcade formula, %u counters, %u changes of scene and %u attacks %s; the option is %s", (unsigned)N_PLACES, (unsigned)(N_ENTRY + sizeof wc_call / sizeof wc_call[0] + 3), (unsigned)N_ATT, g_ready ? "ready" : "NOT READY, no slowdown", ov_wait_control() ? "ON" : "off");
}

// ---- log: what each scene was slowed, or would have been with the option off ----
static const char *scene_name(int s, char *b, int n) {
  static const struct { int8_t from, to, stage; const char *what; } T[] = {
    {0, 0, 0, "no scene"}, {1, 1, 0, "scene before the last bosses / second loop"}, {2, 2, 0, "warning"}, {3, 3, 1, "opening"}, {4, 4, 1, "stage"}, {5, 5, 1, "big tank"}, {6, 8, 1, "mid-boss"}, {9, 11, 1, "mid-boss (hidden route)"}, {12, 14, 1, "boss"},
    {15, 16, 2, "stage"}, {17, 19, 2, "mid-boss"}, {20, 22, 2, "mid-boss (hidden route)"}, {23, 26, 2, "boss"}, {27, 28, 3, "stage"}, {30, 30, 3, "core"}, {31, 33, 3, "mid-boss"}, {34, 36, 3, "mid-boss (hidden route)"}, {37, 41, 3, "boss"},
    {42, 42, 4, "stage"}, {43, 43, 4, "big jet"}, {45, 47, 4, "mid-boss"}, {48, 50, 4, "mid-boss (hidden route)"}, {51, 55, 4, "boss"}, {56, 57, 5, "stage"}, {58, 58, 5, "bit"}, {60, 60, 5, "hangar"}, {61, 61, 5, "big ship"},
    {62, 64, 5, "mid-boss 1"}, {65, 67, 5, "mid-boss 1 (hidden route)"}, {68, 70, 5, "mid-boss 2"}, {71, 73, 5, "mid-boss 2 (or its hidden route)"}, {74, 76, 5, "mid-boss 3"}, {77, 81, 5, "boss"}, {82, 84, 0, "extra boss"}, {85, 88, 0, "last boss"}};
  for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (s >= T[i].from && s <= T[i].to) { if (T[i].stage) snprintf(b, n, "stage %d, %s", T[i].stage, T[i].what); else snprintf(b, n, "%s", T[i].what); return b; }
  return "?";
}
static struct { int scene, on, loop, diff; uint32_t n, held, one, more, refreshes, soft, chip, cells, bullets, lost, near; int attack, pos; double ms, ms_max; uint32_t top[WC_KINDS]; int part; } W;
static void report(void) {
  static const char *const nm[WC_KINDS] = {"pieces of picture", "blended", "bullets", "bullets clearing", "effects", "effects out", "bullets erased", "small stars", "big stars", "enemies", "gun sites", "tests: shot", "tests: ship", "tests: laser", "tests: aura",
    "tests: bullet", "tests: enemy", "shots", "beams", "tests: bee", "digits", "score numbers"};
  char b[48], q[200]; int o = 0;
  static int lines;
  if ((W.n >= 120 || W.held) && lines++ < 900) {
    float c[WC_KINDS]; for (int i = 0; i < WC_KINDS; i++) c[i] = (float)W.top[i] * wc_cost[W.part][i] * 0.001f;
    for (int j = 0; j < 4; j++) { int m = 0; for (int i = 1; i < WC_KINDS; i++) if (c[i] > c[m]) m = i; if (c[m] <= 0) break;
      o += snprintf(q + o, sizeof q - o, "%s%s %.1f (%u)", j ? ", " : "", nm[m], c[m], (unsigned)W.top[m]); if (o >= (int)sizeof q) o = sizeof q - 1; c[m] = 0; }
    dslogv("[not bound: the game's own pace] wait control %s: scene %d (%s), attack %d, from step %d, loop %d, %s: %u of %u steps %s (%u by 1 refresh, %u by more; %.1f s in all; slow motion %u; %u by the picture chip, cells %u max; %u more over 13 ms); bullets %u max, %u not made by the limit of %d; arcade time %.1f ms avg, %.1f max of 16.7. The longest step: %s",
      W.on ? "ON" : "off, only measured", W.scene, scene_name(W.scene, b, sizeof b), W.attack, W.pos, W.loop + 1, (const char *[]){"NOVICE", "NORMAL", "HARD"}[W.diff > 2 ? 2 : W.diff], (unsigned)W.held, (unsigned)W.n,
      W.on ? "held" : "would be held", (unsigned)W.one, (unsigned)W.more, W.refreshes / 60.0, (unsigned)W.soft, (unsigned)W.chip, (unsigned)W.cells, (unsigned)W.near, (unsigned)W.bullets, (unsigned)W.lost, bul_limit(), W.ms / W.n, W.ms_max, o ? q : "-");
  }
  memset(&W, 0, sizeof W);
}

// ---- the last step, for the log when a picture of the screen is saved (L + R + SELECT) ----
static struct { int scene, attack, pos, part; float ms, gpu; uint32_t x, cells, n[WC_KINDS]; } M;
void waitctl_mark(const char *path) {
  if (!g_ready || !M.scene) return;
  char b[48]; dslogv("[not bound: the game's own pace] wait control, mark %s: scene %d (%s), attack %d, step %d of the stage: arcade time %.1f ms (picture chip %.1f, %u cells), %u refreshes more; %u bullets, %u blended, %u pieces, %u effects, %u enemies, tests %u shot, %u bullet, %u enemy; %u bullets erased, %u clearing, stars %u and %u",
    path, M.scene, scene_name(M.scene, b, sizeof b), M.attack, M.pos, M.ms, M.gpu, (unsigned)M.cells, (unsigned)M.x, (unsigned)M.n[W_BULLET], (unsigned)M.n[W_BLEND], (unsigned)M.n[W_PIECE], (unsigned)M.n[W_EFFECT], (unsigned)M.n[W_ENEMY],
    (unsigned)M.n[W_C_SHOT], (unsigned)M.n[W_C_BULLET], (unsigned)M.n[W_C_ENEMY], (unsigned)M.n[W_ERASED], (unsigned)M.n[W_CLEAR], (unsigned)M.n[W_STAR_S], (unsigned)M.n[W_STAR_L]);
}

// ---- the step ----
static int g_extra, g_due, g_begun; static uint16_t g_v0;
static int boss_of(int s) { return (s >= 13 && s <= 14) || (s >= 24 && s <= 26) || (s >= 38 && s <= 41) || (s >= 52 && s <= 55) || (s >= 78 && s <= 81) || (s >= 86 && s <= 88) ? 1 : s >= 83 && s <= 84 ? 2 : 0; }
void waitctl_step_begin(void) {        // just before +[GameMain MainLoop]
  { extern void bul_step(void); bul_step(); }                          // density.c
  if (!g_ready) return;
  memset(g_n, 0, sizeof g_n); memset(g_out, 0, sizeof g_out); g_cells = 0; g_lost = 0; g_v0 = (uint16_t)sceDisplayGetVcount(); g_begun = 1; g_extra = g_due = 0;
}
void waitctl_step_end(void) {          // just after
  if (!g_ready || !g_begun) return;
  if (!pad_run_active()) { g_scene = 0; g_pos = g_attack = 0; if (W.n) report(); return; }              // menus
  int on = ov_wait_control(), diff = G32(A_DIFFIC), loop = G32(A_LOOP) != 0, s = g_scene, soft = G32(A_WAIT) > 1;   // (in the pause the game itself puts 1)
  float ms = 0, gpu = 0; WcPlace p = {(int)G32(A_STAGE), loop, G32(A_ROUTE) != 0, g_pos, boss_of(s), g_attack};
  if (pad_in_play()) {                                                 // not with the pause or a question on the screen
    uint32_t bw = (uint32_t)PTR(A_BULWORK); g_n[W_ENEMY] = G16(A_ENECOUNT); g_n[W_BULLET] = bw ? *(volatile uint32_t *)(uintptr_t)(bw + 0x27108) : 0;
    ms = wc_ms(&p, g_n, g_cells, &gpu); g_pos++;
  }
  float add; int part = wc_part(&p, &add); uint32_t x = wc_extra(ms, part, soft);
  if (x > 10) { static int k; if (k++ < 5) dslog("[warning] wait control: %u refreshes asked (scene %d, %.1f ms), 10 given", (unsigned)x, s, ms); x = 10; }
  int att = s >= 78 ? g_attack : 0;                                    // (the last bosses, attack by attack)
  if (s != W.scene || att != W.attack || W.n >= 900 || on != W.on || loop != W.loop || diff != W.diff) { if (W.n) report(); W.scene = s; W.attack = att; W.pos = p.pos; W.on = on; W.loop = loop; W.diff = diff; }
  if (s || x) { W.n++; if (soft && ms < 16.6666f) W.soft++; if (ms >= 16.6666f && gpu >= ms) W.chip++; if (g_cells > W.cells) W.cells = g_cells;
    if (g_n[W_BULLET] > W.bullets) W.bullets = g_n[W_BULLET]; W.lost += g_lost; if (ms >= 13 && ms < 16.6666f) W.near++; W.ms += ms; if (ms > W.ms_max) { W.ms_max = ms; memcpy(W.top, g_n, sizeof g_n); W.part = part; }
    if (x) { W.held++; W.refreshes += x; if (x == 1) W.one++; else W.more++; } }
  M.scene = s; M.attack = att; M.pos = p.pos; M.part = part; M.ms = ms; M.gpu = gpu; M.x = x; M.cells = g_cells; memcpy(M.n, g_n, sizeof g_n);
  if (on) { g_extra = (int)x; g_due = 1 + g_extra; }
}
// End of a turn of the main loop, once the picture was handed over and before the buttons are read: the next step starts 1 + extra
// refreshes after the last one. Counted from the refresh in which the last one started, so time lost by a late picture is not added.
// (With the option on it is done for every step: after a hold no picture waits for the display, and the next step would begin
// at once and win back the refresh that was held.)
void waitctl_hold(void) {
  extern void slowdown_note(unsigned us, int n);
  if (!g_due) return;
  int due = g_due; uint64_t t0 = sceKernelGetProcessTimeWide();
  for (int i = 0; i < due && (int16_t)((uint16_t)sceDisplayGetVcount() - g_v0) < due; i++) sceDisplayWaitVblankStart();
  if (g_extra) slowdown_note((unsigned)(sceKernelGetProcessTimeWide() - t0), due);
  g_extra = g_due = 0;
}
