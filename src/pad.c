// Physical controls of DoDonPachi Resurrection HD (build 2a), and what the port knows about the state of the game.
//
// The game still has the arcade's input words (one per player; bits: 0x01 up, 0x02 down, 0x04 left, 0x08 right, 0x10 laser button,
// 0x20 bomb, 0x40 shot off, 0x80 hyper, 0x100 pause). iOS fills them from the touch buttons in _CVInputReadData. Here the game's
// function runs first and then the Vita's buttons are added, so that everything that reads them (the ship, its options) agrees.
//
//  - Movement: FighterMove (0x3d7b0) keeps the arcade's code for a lever, with the speed of each ship, style, shot, laser and
//    hyper; the iPhone uses it only when the game itself moves the ship (_GMPosMoveOnCheck). With the physical controls it is
//    used always. The limits of the screen are applied afterwards by the same function, as with the finger.
//  - Shot: on iOS the ship shoots by itself and one button turns the laser on. The fighter keeps it in byte +0x195: 0 nothing,
//    1 shot, 3 laser. With the physical controls that byte comes from the buttons, as the arcade: pressed = shot, held = laser.
#include <string.h>
#include <psp2/ctrl.h>
#include "objc.h"
#include "ds.h"
#include "sprites.h"
#include "bezel.h"
#define G16(a) (*(volatile int16_t *)G(a))
#define G8(a)  (*(volatile int8_t *)G(a))
#define PTR(a) (*(volatile uint32_t *)G(a))

#define A_CONTROL  0x929b04    // _GameConrtrolMain: 0 start, 1 warning, 2 reset, 3 initial tasks, 5 GameManager (menus and game), 6 end
#include "ahead.h"
#define A_MANAGER  0x929bbc    // GameManager: +0x54 its state
#define A_PAUSE    0x651b14    // _g_pause
#define A_PAUSEG   0x9b84b0    // _g_pausegamen: +0 0 = menu, 1 = question
#define A_CONTG    0x9b84aa    // _g_continuebutton: +2 on screen, +4 answer (-1 = none yet)
#define A_SKIPG    0x9b84c8    // _g_skipgamen: +2 on screen
#define A_SKIPSTEP 0x651bf0    // _g_edskipstep: 0 = the button, 1.. = its question
#define A_LAYOUT   0x9b8474    // _g_buttonlayout: +0 kind (4 = all the buttons), +2 on screen
#define A_REVERSE  0x651e6e    // _g_opReverseView
#define A_GAMEMODE 0x40cccc    // _g_gamemode: 0 = the iPhone's own mode
#define A_PRACTICE 0x40ccea    // _g_PracticeMode
#define A_PRACSTAGE 0x40ccec   // _g_pracstage
#define A_PRACROUND 0x40ccee   // _g_pracround: 0 first loop, 1 second, 2 second of the hidden route
#define A_PRACANOTHER 0x40ccf0 // _g_pracanother
#define A_OPLASER  0x651bcc    // option: 1 = the laser while the button is held
#define A_HCALPHA  0x651c76    // _m_HCAlpha: its drawing on the screen
#define A_HCACTIVE 0x651c74    // _m_HCActive: phases of the iPhone mode's hyper cannon
#define A_ZOOM     0x651b10    // _g_zoommode
#define A_OFSX     0x40ccc0
#define A_OFSY     0x40ccc4
#define A_IN_N     0x3e8428    // -> held, one word per player
#define A_IN_M     0x3e8408    // -> pressed in this frame
enum { B_UP = 1, B_DOWN = 2, B_LEFT = 4, B_RIGHT = 8, B_LASER = 0x10, B_BOMB = 0x20, B_SHOTOFF = 0x40, B_HYPER = 0x80, B_PAUSE = 0x100 };

extern uint32_t ov_btn(int); extern int ov_is_open(void);
enum { O_SHOT, O_BOMB, O_RAPID, O_AUTO, O_CHANGE, O_HYPER };
static int g_physical = 1, g_autoshot, g_auto_laser, g_pause_req;
static uint32_t g_now, g_pressed, g_dirs;       // buttons held, pressed since the game last read them, lever bits
static float g_sx, g_sy, g_rsx, g_rsy;          // sticks, -1..1
void pad_right_stick(int x, int y) { g_rsx = (x - 128) / 127.0f; g_rsy = (y - 128) / 127.0f; }

// ---------------- state of the game ----------------
static int control(void) { return g_base ? G32(A_CONTROL) : -1; }
static int manager(void) { return control() == 5 ? (uint16_t)G16(A_MANAGER + 0x54) : -1; }
// GameManager: 0 start, 1 menus (mode, ship, style, options), 2-3 the run is prepared, 4 play, 5 game over, 6 name, 7 ending, 8 leaving.
extern int cheat_stage(void);     // cheats.c: 0 in the release
int pad_manager(int *stage) {   // stage: 0-4, then the extra boss (as GMGetStage)
  int m = manager(); if (m >= 0) *stage = G32(A_MANAGER + 0x5c);
  // State 2 (ship, style and take-off): the game still has the stage of the run before. A run begins at the first one; Arcade
  // Practice, at the one chosen (_g_pracstage), as SelectMain does (0xec328).
  if (m == 2) *stage = G16(A_PRACTICE) ? (int16_t)G16(A_PRACSTAGE) : cheat_stage();
  // Practice of "Stage 6" (the last boss): until the fight the game has a 0 here; in a whole run, the 4 of Stage 5
  else if ((m == 3 || m == 4) && G16(A_PRACTICE) && G16(A_PRACSTAGE) == 5 && *stage < 5) *stage = 4;
  return m;
}
int pad_run_active(void) { int m = manager(); return m >= 2 && m <= 7; }          // 444 MHz; the menus go at 333
static int paused(void) { return G32(A_PAUSE) != 0; }
static int skip_shown(void) { return G16(A_SKIPG + 2) != 0; }
int pad_quit_dialog(void) { return manager() == 4 && paused() && G8(A_PAUSEG) == 1; }
int pad_game_paused(void) { return manager() == 4 && paused() && G8(A_PAUSEG) == 0; }
int pad_continue_dialog(void) { return manager() == 4 && !paused() && G16(A_CONTG + 2) != 0 && G8(A_CONTG + 4) == -1; }
int pad_in_play(void) { return manager() == 4 && !paused() && !G16(A_CONTG + 2) && !skip_shown(); }
int pad_can_pause(void) { return pad_in_play() && G16(A_LAYOUT + 2) != 0; }
int pad_pointer_mode(void) { return !pad_in_play(); }
// The game's Sound option, kept for each mode: 1 = "Smartphone" in the present one (MusicArrangeCheck)
int pad_sound_smartphone(void) { return g_base && control() == 5 ? ((IMPL int (*)(void))G(0xee1fc))() : 0; }
int pad_epilogue(void) { return manager() == 7; }
void pad_request_pause(void) { g_pause_req = 1; }
// Where the questions have their buttons (points of the 320x480 screen; read in the code of _pauseMain, _continueMain, _skipMain).
static void place(int x, int y, int xr, int yr, float *px, float *py) {
  int r = G16(A_REVERSE) != 0; *px = (r ? xr : x) + G32(A_OFSX); *py = (r ? yr : y) + G32(A_OFSY); }
// The results of a stage (CompleteMain, 0x27ca4; its step at 0x53f184): 5 = counting, a touch hurries it; 6 = waiting for a new touch.
int pad_results(void) { int s = manager() == 4 && !paused() ? G32(0x53f184) : 0; return s == 5 || s == 6; }
int pad_place(int what, float *x, float *y) {   // 0 resume, 1 quit, 2 yes, 3 no, 4 skip
  switch (what) {
    case 0: place(160, 260, 160, 220, x, y); return 1;
    case 1: if (G16(A_PRACTICE)) place(160, 380, 160, 100, x, y); else place(160, 340, 160, 140, x, y); return 1;
    case 2: place(80, 260, 240, 220, x, y); return 1;
    case 3: place(240, 260, 80, 220, x, y); return 1;
    case 4: if (!skip_shown() || G32(A_SKIPSTEP)) return 0; place(28, 452, 292, 28, x, y); return 1;
  }
  return 0;
}

// ---------------- controls ----------------
void pad_set_physical(int p) {
  if (p == g_physical) return;
  g_physical = p; dslogv("controls: %s", p ? "physical (touch buttons hidden)" : "touch screen");
}
int pad_physical(void) { return g_physical; }
void pad_orient_changed(void) { extern int gfx_orient(void); g_autoshot = gfx_orient() ? 1 : 0; }
// The side shot of Type C has a glow, drawn over it with an offset of two bytes from 0x920650-0x92065f (_g_oshot_a_ofs_C). They are
// zeros and no code of the game writes them, but in 4c they had other values during a whole session: the glow appeared 103 pixels to
// the side and 110 below its shot. Until the cause is known they go back to zero, and the log says when and what they had.
static void glow_guard(void) {
  if (!g_base) return;
  uint32_t *p = (uint32_t *)G(0x920650); if (!(p[0] | p[1] | p[2] | p[3])) return;
  static uint32_t n; n++;
  if (n <= 12 || !(n % 600)) { int st = -1, m = pad_manager(&st); const uint32_t *q = p - 16;
    dslog("[warning] offsets of Type C's glow overwritten (%u times): %08x %08x %08x %08x; state %d, stage %d, loop %d", (unsigned)n, (unsigned)p[0], (unsigned)p[1], (unsigned)p[2], (unsigned)p[3], m, st, (int)G32(A_MANAGER + 0x64));
    if (n <= 3) for (int i = 0; i < 40; i += 8) dslog("  game+%#x: %08x %08x %08x %08x %08x %08x %08x %08x", 0x920610 + 4 * i, (unsigned)q[i], (unsigned)q[i + 1], (unsigned)q[i + 2], (unsigned)q[i + 3], (unsigned)q[i + 4], (unsigned)q[i + 5], (unsigned)q[i + 6], (unsigned)q[i + 7]); }
  p[0] = p[1] = p[2] = p[3] = 0;
}
void pad_update(uint32_t buttons, int lx, int ly) {   // input.c, once per frame
  static uint32_t prev; int dx = 0, dy = 0, ax = lx - 128, ay = ly - 128;
  if (buttons & SCE_CTRL_SELECT) { buttons = 0; ax = ay = 0; }      // SELECT combinations belong to the port
  if (buttons & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_UP | SCE_CTRL_DOWN)) {   // the d-pad before the stick
    dx = buttons & SCE_CTRL_LEFT ? -1 : buttons & SCE_CTRL_RIGHT ? 1 : 0; dy = buttons & SCE_CTRL_UP ? -1 : buttons & SCE_CTRL_DOWN ? 1 : 0;
  } else if (ax * ax + ay * ay > 56 * 56) {           // stick: 8 directions, sectors of 45 degrees (tan 22.5 = 0.414)
    int x = ax < 0 ? -ax : ax, y = ay < 0 ? -ay : ay;
    if (x * 1000 > y * 414) dx = ax < 0 ? -1 : 1;
    if (y * 1000 > x * 414) dy = ay < 0 ? -1 : 1;
  }
  g_sx = ax / 127.0f; g_sy = ay / 127.0f;
  g_dirs = (dy < 0 ? B_UP : dy > 0 ? B_DOWN : 0) | (dx < 0 ? B_LEFT : dx > 0 ? B_RIGHT : 0);
  uint32_t pr = buttons & ~prev; prev = buttons; g_now = buttons;
  { extern void records_buttons(uint32_t); records_buttons(pr); }                          // Local Score: L / R, difficulty
  glow_guard();
  { int st = -1, m = pad_manager(&st); extern int gfx_sd_wanted(void);                      // the next stage, read in the background
    ahead_tick(m, st, G32(A_MANAGER + 0x184), G32(A_MANAGER + 0x188), G16(A_PRACTICE) || G16(A_MANAGER + 0x134), m == 4 ? ((IMPL int (*)(void))G(0xee1fc))() : 0, gfx_sd_wanted()); }
  if (!pad_in_play() || ov_is_open()) { g_pressed = 0; return; }
  g_pressed |= pr;
  if (pr & ov_btn(O_AUTO)) { g_autoshot = !g_autoshot; dslogv("controls: automatic shot %s", g_autoshot ? "on" : "off"); }
  if ((pr & ov_btn(O_CHANGE)) && g_autoshot) { g_auto_laser = !g_auto_laser; dslogv("controls: automatic shot -> %s", g_auto_laser ? "laser" : "shot"); }
}
// The iPhone mode's hyper cannon asks to turn a wheel with a finger around the ship: either stick turns it too (the ship stays still).
int pad_wheel(float *x, float *y) {
  if (!g_base || !g_physical || !pad_in_play() || G32(A_GAMEMODE) || G16(A_HCACTIVE) != 1) return 0;
  // Both sticks serve; the one that began to turn keeps the ship until it is let go, so two moved at once do not fight.
  static int who; float l = g_sx * g_sx + g_sy * g_sy, r = g_rsx * g_rsx + g_rsy * g_rsy;
  if (who == 1 && l < 0.36f) who = 0; if (who == 2 && r < 0.36f) who = 0;
  if (!who) who = r >= 0.36f && r >= l ? 2 : l >= 0.36f ? 1 : 0;
  if (!who) return 0;
  float x1 = who == 2 ? g_rsx : g_sx, y1 = who == 2 ? g_rsy : g_sy;
  int z = G32(A_ZOOM), cy = z == 1 ? 288 : z == 2 ? 320 : 240; if (G16(A_REVERSE)) cy = 480 - cy;
  *x = 160 + 70 * x1; *y = cy + 70 * y1; return 1;
}
// ---- UNLOCK ALL (Options menu) ----
// What the game opens with the progress: the stages of Arcade Practice (first loop, second loop, second loop of the hidden route), its
// hidden route, Hibachi as a ship (Smartphone Mode; its record, in the ranking, too) and the sound options. In the menus (states 1 and 2) the game sees everything open;
// out of them, its own values again, so what is really reached is saved as always and save.dat never gets anything else.
extern int ov_unlock_all(void);
static void unlock_step(void) {
  static const struct { uint32_t a; int16_t v; uint8_t flag; } U[] = {   // flags: 0 closed, 1 just opened (the game tells it), 2 open
    {0x651e08, 2, 1}, {0x651e0a, 2, 1}, {0x651e0c, 1, 1}, {0x651e0e, 1, 1}, {0x651e10, 1, 1}, {0x651e12, 4, 0}, {0x651e14, 5, 0}, {0x651e16, 5, 0}};
  enum { NU = sizeof U / sizeof U[0] };
  static int16_t real[NU]; static int on; int m = manager(), want = ov_unlock_all() && (m == 1 || m == 2);
  if (want == on) return;
  for (int i = 0; i < NU; i++) {
    if (want) { real[i] = (int16_t)G16(U[i].a); if (U[i].flag ? !real[i] : real[i] < U[i].v) G16(U[i].a) = U[i].v; }
    else if (!U[i].flag || !real[i]) G16(U[i].a) = real[i];
  }
  // switched off in the menus with something closed still chosen in Practice: back to stage 1 of the first loop, normal route
  if (!want && m == 1 && (!real[3] || !real[4] || !real[2])) { G16(A_PRACROUND) = 0; G16(A_PRACSTAGE) = 0; G16(A_PRACANOTHER) = 0; }
  if (!want && m == 1 && !real[0] && G16(0x40ccf4) == 3) G16(0x40ccf4) = 0;       // _g_practype: Hibachi was chosen in Smartphone Practice
  on = want;
  static int n; if (n++ < 20) dslog("unlock all: %s (own progress: stage %d; second loop %d/%d, stages %d/%d; hidden route %d, Hibachi %d)", on ? "menus open" : "the game's own values",
                                    real[5] + 1, real[3], real[4], real[6] + 1, real[7] + 1, real[2], real[0]);
}
static void log_state(void) {
  static int lc = -9, lm = -9, lp = -9; int c = control(), m = manager(), p = paused() | (G16(A_CONTG + 2) != 0) << 1 | skip_shown() << 2;
  if (c == lc && m == lm && p == lp) return;
  static int n; if (n++ < 400) dslogv("game state: control %d, manager %d%s%s%s", c, m, p & 1 ? ", paused" : "", p & 2 ? ", CONTINUE?" : "", p & 4 ? ", SKIP" : "");
  lc = c; lm = m; lp = p;
}
// ---- hook: _CVInputReadData, called at 0xaa10 at the start of every step of the game ----
__attribute__((used)) void pad_input_c(void) {
  ((IMPL void (*)(void))G(0xd8b0))();
  { extern void records_step(void); records_step(); }     // records.c, before unlock_step
  log_state(); unlock_step();
  if (manager() == 2) G32(0x53f184) = 0;      // a practice run ends with the results still "waiting"
  if (manager() != 4) { g_pause_req = 0; g_pressed = 0; return; }
  uint32_t *N = (uint32_t *)(uintptr_t)PTR(A_IN_N), *M = (uint32_t *)(uintptr_t)PTR(A_IN_M);
  if (g_pause_req) { g_pause_req = 0; M[0] |= B_PAUSE; N[0] |= B_PAUSE; }        // the game's own pause button
  if (!g_physical || !pad_in_play()) return;
  static uint32_t last; uint32_t d = g_dirs, b = 0, p = 0;
  if (G16(A_REVERSE)) d = (d & 5) << 1 | (d & 10) >> 1;                          // the picture is upside down
  if (g_now & ov_btn(O_BOMB)) b |= B_BOMB; if (g_pressed & ov_btn(O_BOMB)) p |= B_BOMB;     // bomb; in Power style, change of shot
  if (g_now & ov_btn(O_HYPER)) b |= B_HYPER; if (g_pressed & ov_btn(O_HYPER)) p |= B_HYPER;
  N[0] = (N[0] & ~0xffu) | d | b | p; M[0] = (M[0] & ~0xffu) | (d & ~last) | p;
  last = d; g_pressed &= ov_btn(O_SHOT);
}
// ---- hook: FighterMove asks at 0x3d7d8 whether the ship is moved with a lever ----
__attribute__((used)) uint32_t pad_lever_c(uint8_t *f) {
  uint32_t own = (uint16_t)G16(A_MANAGER + 0x84);
  if (own || !g_physical || G16(A_HCACTIVE)) return own;
  // The drawing that asks to turn the ship fades in the finger's code, which the lever leaves out: if the cannon ended before it was
  // gone (a hit, or time over), it stayed on the screen.
  int al = G16(A_HCALPHA); if (al > 0) G16(A_HCALPHA) = al > 4 ? al - 4 : 0;
  // what the finger's code does when the finger is still: the tilt of the ship's options goes back to zero
  int32_t *t = (int32_t *)(f + 0x190); if (*t > 0) --*t; else if (*t < 0) ++*t;
  int16_t *a = (int16_t *)(f + 0xd0), *b = (int16_t *)(f + 0xd8);
  if (*a < 0) { *a += 4; if (*a > 0) *a = 0; } if (*b > 0) { *b -= 4; if (*b < 0) *b = 0; }
  return 1;
}
// ---- hook: FighterPlayer reads the input at 0x3e79c ----
__attribute__((used)) void pad_ship_c(uint32_t pcon, uint32_t *N, uint32_t *M, uint8_t *f) {
  ((IMPL void (*)(uint32_t, uint32_t *, uint32_t *))G(0x624dc))(pcon, N, M);
  static int ours, held;
  uint8_t *st = f + 0x195;
  if (!g_physical) { if (ours) { ours = 0; if (!*st) *st = 1; } held = 0; return; }     // the finger's game: always shooting
  ours = 1;
  if (G16(A_HCACTIVE)) { held = 0; return; }
  int laser = 0, shot = 0;
  if (g_now & ov_btn(O_SHOT)) { if (!held || (g_pressed & ov_btn(O_SHOT))) shot = 1; else laser = 1; held = 1; }
  else { held = 0; if (g_pressed & ov_btn(O_SHOT)) shot = 1; }                           // a tap shorter than a frame
  g_pressed &= ~ov_btn(O_SHOT);
  if (!shot && !laser) { if (g_now & ov_btn(O_RAPID)) shot = 1; else if (g_autoshot) { if (g_auto_laser) laser = 1; else shot = 1; } }
  *st = laser ? 3 : shot ? 1 : 0;
  *N &= ~(uint32_t)(B_LASER | B_SHOTOFF); *M &= ~(uint32_t)(B_LASER | B_SHOTOFF);
  if (laser && G32(A_OPLASER)) *N |= B_LASER;     // with that option the byte is worked out again from the button
}
// ---- hook: the touch buttons are drawn at 0x7c50 ----
// They are only moved off the screen: the picture of the play is put on the screen with them, in the same list of sprites.
__attribute__((used)) void pad_buttons_c(void) {
  int32_t *cnt = (int32_t *)(uintptr_t)PTR(0x3e83a4); int n0 = *cnt;
  ((IMPL void (*)(void))G(0x20620c))();
  if (!g_physical || G8(A_LAYOUT) < 3) return;
  SprRec *r = (SprRec *)(uintptr_t)PTR(0x3e839c); int n = *cnt; if (n > SPR_MAX) n = SPR_MAX;
  for (int i = n0; i < n; i++) r[i].x = -30000.0f;
}

// ---- hooks: the music of the two last bosses starts when they appear (StExbInit, 0x1fdee8; StExbMode_2_Main, 0x1f8d68) ----
static void boss(int k, const char *name) { bz_boss(k, G32(A_MANAGER + 0x5c)); dslog("game: %s appears (stage value %d)", name, (int)G32(A_MANAGER + 0x5c)); }
__attribute__((used)) void pad_boss1_c(void) { ((IMPL void (*)(void))G(0xeeec4))(); boss(BZ_TAISA, "Taisabachi"); }
__attribute__((used)) void pad_boss2_c(void) { ((IMPL void (*)(void))G(0xeee5c))(); boss(BZ_HIBA, "Hibachi"); }

// ---- Type B: the slant of the options and of their shots, with the buttons ----
// The iPhone version slants both by how much the ship moved in the step, so the shots straighten against the edge of the screen, and
// never beyond 32 (22.5 degrees). In the arcade (1.5, read in the PC version): the shots go by the lever alone, one unit per step up to
// 64 (45 degrees), and the place of the options by the lever while the ship moves, one unit up to 32. With the finger, as in the iPhone.
static int lever_on(void) { return g_physical && !(uint16_t)G16(A_MANAGER + 0x84) && !G16(A_HCACTIVE); }
// The three styles ask here (PCONGetBOptDir) for the slant of the shots of an option (o - 0x5a), with a direction held (dir: 4 left,
// 8 right); the game itself adds the 2 more of a change of side and the limit of 64, as the arcade does.
__attribute__((used)) int pad_slant_c(uint8_t *pcon, uint32_t dir, uint8_t *o) {
  if (!lever_on()) return *(int32_t *)(pcon + 0xa8);
  return *(int16_t *)(o - 0x5a) + (dir & 8 ? 1 : -1);
}
// FighterPlayer, 0x3fd9c: the place of the options (f + 0xcc). Returns 1 if it is done here.
__attribute__((used)) int pad_opts_c(uint8_t *f, uint32_t in) {
  if (!lever_on() || !*(int32_t *)(f + 0x14)) return 0;                // not moving: back to the centre, the same in both versions
  int v = *(int16_t *)(f + 0xcc);
  if (G16(A_REVERSE)) in = (in & 4) << 1 | (in & 8) >> 1;
  if (in & 4) { v--; if (v > 1) v--; if (v < -32) v = -32; }
  if (in & 8) { v++; if (v < 0) v++; if (v > 32) v = 32; }
  *(int16_t *)(f + 0xcc) = (int16_t)v; return 1;
}
__asm__(".arm\n .align 2\n .global pad_th_opts\n .type pad_th_opts, %function\n pad_th_opts:\n"
        "  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n  mov r0, r10\n  mov r1, r8\n  ldr r12, =pad_opts_c\n  blx r12\n  mov sp, r4\n  pop {r4, lr}\n"
        "  ldr r12, =g_opts_back\n  cmp r0, #0\n  ldrne pc, [r12]\n  ldr r3, [r10, #0x14]\n  cmp r3, #0\n  ldr pc, [r12, #4]\n .ltorg\n .thumb\n");
void pad_th_opts(void); uint32_t g_opts_back[2];

// ---- the finger moves the ship 1:1 (FighterMove, 0x3dccc) ----
// The iPhone version takes a point of the finger for a pixel of the arcade, whatever the size of the picture (Screen Size in the game's
// options): with the picture at 240 points the ship goes with the finger, at 288 it goes 1.2 times as far, at 320 (the whole width) 1.33.
// The iPad version corrects it at this place and always goes with the finger: the same here. The buttons and the stick do not pass by it.
// Only the movement is changed: the tilt of the ship's picture goes by the finger, as always, and the hyper cannon's own trip to the
// centre (phase 2) keeps its speed.
static int32_t touch_scaled(int32_t v, int zoom) { return zoom == 1 ? (int32_t)((int64_t)v * 5 / 6) : zoom == 2 ? (int32_t)((int64_t)v * 3 / 4) : v; }
__attribute__((used)) void pad_finger_c(uint8_t *f) {
  if (G16(A_HCACTIVE) == 2) return;
  int z = G32(A_ZOOM); int32_t *m = (int32_t *)(f + 0x14); m[0] = touch_scaled(m[0], z); m[1] = touch_scaled(m[1], z);
}
__asm__(".arm\n .align 2\n .global pad_th_finger\n .type pad_th_finger, %function\n pad_th_finger:\n"
        "  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n  mov r0, r5\n  ldr r12, =pad_finger_c\n  blx r12\n"
        "  mov sp, r4\n  pop {r4, lr}\n  ldr r12, =g_finger_back\n  ldr pc, [r12]\n .ltorg\n .thumb\n");
void pad_th_finger(void); uint32_t g_finger_back;

// ---- installation ----
// Each call ("bl") of the game is redirected to a jump placed next to the executable. The stack is aligned to 8 bytes, as our
// code needs; the fourth argument is the register that holds the fighter at that place.
#define THUNK(name, pre, fn) \
  ".global " name "\n .type " name ", %function\n " name ":\n" pre "  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n" \
  "  ldr r12, =" fn "\n  blx r12\n  mov sp, r4\n  pop {r4, pc}\n .ltorg\n"
__asm__(".arm\n .align 2\n" THUNK("pad_th_input", "", "pad_input_c") THUNK("pad_th_lever", "  mov r0, r5\n", "pad_lever_c")
        THUNK("pad_th_ship", "  mov r3, r10\n", "pad_ship_c") THUNK("pad_th_buttons", "", "pad_buttons_c")
        THUNK("pad_th_boss1", "", "pad_boss1_c") THUNK("pad_th_boss2", "", "pad_boss2_c")
        THUNK("pad_th_slant", "  mov r2, r4\n", "pad_slant_c") ".thumb\n");
void pad_th_input(void), pad_th_lever(void), pad_th_ship(void), pad_th_buttons(void), pad_th_boss1(void), pad_th_boss2(void), pad_th_slant(void);
extern uintptr_t g_hook_area;
static int hook_bl(uint32_t vm, uint32_t to, void *target) {   // the "bl" at vm must go to the function "to"
  static uint32_t slot; uint32_t *p = (uint32_t *)G(vm), *t = (uint32_t *)(g_hook_area + 8 * slot);
  uint32_t want = 0xeb000000u | (((to - (vm + 8)) >> 2) & 0xffffff);
  if (slot >= 128) { dslog("[warning] controls: no room for more hooks"); return 0; }     // the rest of the area is waitctl.c's
  if (*p != want) { dslog("[warning] controls: unexpected code at game+%#x (%08x), hook not installed", (unsigned)vm, (unsigned)*p); return 0; }
  t[0] = 0xe51ff004; t[1] = (uint32_t)(uintptr_t)target; slot++;                  // ldr pc, [pc, #-4]
  *p = 0xeb000000u | ((((uint32_t)(uintptr_t)t - ((uint32_t)(uintptr_t)p + 8)) >> 2) & 0xffffff);
  return 1;
}
void pad_patch_code(void) {   // loader.c, before the caches are flushed
  int a = hook_bl(0xaa10, 0xd8b0, pad_th_input), b = hook_bl(0x3d7d8, 0x596d0, pad_th_lever),
      c = hook_bl(0x3e79c, 0x624dc, pad_th_ship), d = hook_bl(0x7c50, 0x20620c, pad_th_buttons),
      e = hook_bl(0x1fdee8, 0xeeec4, pad_th_boss1), f = hook_bl(0x1f8d68, 0xeee5c, pad_th_boss2);
  dslog("controls: input %s, movement %s, shot %s, hiding of the touch buttons %s, last bosses %s", a ? "ready" : "OFF", b ? "ready" : "OFF", c ? "ready" : "OFF", d ? "ready" : "OFF", e && f ? "ready" : "OFF");
  int sl = hook_bl(0x45a8c, 0x60928, pad_th_slant) + hook_bl(0x46a40, 0x60928, pad_th_slant) + hook_bl(0x47be4, 0x60928, pad_th_slant);
  g_opts_back[0] = (uint32_t)G(0x3fe9c); g_opts_back[1] = (uint32_t)G(0x3fda4);
  int op = arm_jump(0x3fd9c, 0xe59a3014, pad_th_opts);
  dslog("controls: slant of Type B by the lever, as in the arcade: shots %d of 3 styles, options %s", sl, op ? "ready" : "OFF");
  g_finger_back = (uint32_t)G(0x3dd88);     // the jump takes the place of the iPad's first instruction too: the port is always an iPhone
  dslog("controls: ship 1:1 with the finger %s", arm_jump(0x3dccc, 0x1a00002d, pad_th_finger) ? "ready" : "OFF");
  { extern void records_patch_code(int (*)(uint32_t, uint32_t, void *)); records_patch_code(hook_bl); }   // records.c
  { extern void waitctl_patch_code(int (*)(uint32_t, uint32_t, void *)); waitctl_patch_code(hook_bl); }   // waitctl.c
  { extern void bul_patch_code(int (*)(uint32_t, uint32_t, void *)); bul_patch_code(hook_bl); }   // density.c
  { extern void music_patch_code(int (*)(uint32_t, uint32_t, void *)); music_patch_code(hook_bl); }       // music.c
  { extern void cheat_patch_code(int (*)(uint32_t, uint32_t, void *)); cheat_patch_code(hook_bl); }     // cheats.c: nothing in the release
}
