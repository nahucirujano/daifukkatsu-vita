#include <math.h>
// Input: front touch screen -> UITouch/UIEvent (the game is touch-only: drag to move the ship,
// on-screen buttons) and the Vita's buttons (pad.c).
#include <stdlib.h>
#include <string.h>
#include <psp2/touch.h>
#include <psp2/ctrl.h>
#include <stdio.h>
#include <psp2/io/fcntl.h>
#include "objc.h"
#include "gfx.h"
#include "ds.h"

typedef struct { float x, y; } CGPoint;

// ---------------- NSSet (minimal) ----------------
typedef struct { Class_t *isa; uint32_t n; id v[8]; } Set;
static Class_t *C_Set, *C_Touch, *C_Event;
static Set *set_new(void) { return (Set *)objc_alloc(C_Set, 0); }
IMPL static id Set_newAuto(Class_t *cl, SEL c) { return objc_autorelease_((id)set_new()); }
IMPL static id Set_any(Set *s, SEL c) { return s->n ? s->v[0] : NULL; }
IMPL static uint32_t Set_count(Set *s, SEL c) { return s->n; }
IMPL static id Set_all(Set *s, SEL c) {
  id a = MSG((id)objc_getClass("NSMutableArray"), "array");
  for (uint32_t i = 0; i < s->n; i++) MSG(a, "addObject:", s->v[i]);
  return a;
}
IMPL static int Set_contains(Set *s, SEL c, id o) { for (uint32_t i = 0; i < s->n; i++) if (s->v[i] == o) return 1; return 0; }
typedef struct { uint32_t state; id *items; uint32_t *mut; uint32_t extra[5]; } FastEnum;
static uint32_t g_mut;
IMPL static uint32_t Set_enum(Set *s, SEL c, FastEnum *st, id *buf, uint32_t len) {
  if (st->state) return 0; st->state = 1; st->items = s->v; st->mut = &g_mut; return s->n;
}
IMPL static void Set_dealloc(Set *s, SEL c) { for (uint32_t i = 0; i < s->n; i++) objc_release_(s->v[i]); objc_free_object((id)s); }
static void set_add(Set *s, id o) { if (s->n < 8) s->v[s->n++] = objc_retain_(o); }
IMPL static void Set_addObj(Set *s, SEL c, id o) { set_add(s, o); }

// ---------------- UITouch / UIEvent ----------------
typedef struct { Class_t *isa; int phase, taps; float x, y, px, py; double ts; id view; } Touch;
enum { PH_BEGAN, PH_MOVED, PH_STATIONARY, PH_ENDED, PH_CANCELLED };
// Game coordinates: 320x480 portrait, origin top-left (same as the window: no rotation in this game).
int ui_view_origin(id view, float *ox, float *oy);
id ui_touch_target(float x, float y, id fallback);
static CGPoint loc_in(float x, float y, id view) {
  float ox, oy;
  if (view && ui_view_origin(view, &ox, &oy)) { CGPoint p = {x - ox, y - oy}; return p; }
  CGPoint w = {x, y}; return w;      // window / nil
}
IMPL static CGPoint Touch_loc(Touch *t, SEL c, id view) { return loc_in(t->x, t->y, view); }
IMPL static CGPoint Touch_prev(Touch *t, SEL c, id view) { return loc_in(t->px, t->py, view); }
IMPL static int Touch_phase(Touch *t, SEL c) { return t->phase; }
IMPL static int Touch_taps(Touch *t, SEL c) { return t->taps; }
IMPL static double Touch_ts(Touch *t, SEL c) { return t->ts; }
IMPL static id Touch_view(Touch *t, SEL c) { return t->view; }
typedef struct { Class_t *isa; id all; } Event;
IMPL static id Event_all(Event *e, SEL c) { return e->all; }
IMPL static id Event_forView(Event *e, SEL c, id v) { return e->all; }

#define MAXT 6
static struct { int active, id; Touch *t; } g_tp[MAXT];
static id g_touch_view;
id view_find_responder(const char *sel);
float gfx_scale(void), gfx_scale_y(void); int gfx_ox(void), gfx_oy(void);
double cf_now(void);
void ui_cursor_set_hidden(int h);

// UIEvent allTouches must hold EVERY finger on the screen (also the ones that did not move). Build 4: with
// "Option Control: Hold Down", holding the Open/Close icon with one finger and moving with another reverted
// to Shot, because the event of the moving finger only listed that finger.
static Set *g_all;
static float g_px = 160, g_py = 240; static int g_fingers;      // real touches now on the screen
static int g_pvis, g_pdown;   // menu pointer (see pointer_update)
// synthetic tap
static int g_syn_frames; static float g_syn_x, g_syn_y;
static void syn_tap(float x, float y, const char *why) { g_syn_x = x; g_syn_y = y; g_syn_frames = 3; dslogv("controls: %s -> tap (%d,%d)", why, (int)x, (int)y); }
static void send_touches(const char *sel, Set *set) {
  if (!g_touch_view) return;
  int done[8] = {0};
  for (uint32_t i = 0; i < set->n; i++) {
    if (done[i]) continue;
    id target = ((Touch *)set->v[i])->view;
    Set *sub = set_new();
    for (uint32_t j = i; j < set->n; j++) if (!done[j] && ((Touch *)set->v[j])->view == target) { set_add(sub, set->v[j]); done[j] = 1; }
    Event *e = (Event *)objc_alloc(C_Event, 0); e->all = g_all ? (id)g_all : (id)sub;
    MSG(target, sel, (id)sub, (id)e);
    objc_free_object((id)e); objc_release_((id)sub);
  }
}
void input_poll_touch(void) {
  static int init;
  if (!init) { sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START); init = 1; }
  if (!g_touch_view) g_touch_view = view_find_responder("touchesBegan:withEvent:");
  SceTouchData td; if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &td, 1) < 1) return;

  Set *began = set_new(), *moved = set_new(), *ended = set_new();
  int seen[MAXT] = {0};
  static double last_tap_t; static float last_tap_x, last_tap_y; static int last_taps;
  extern int gfx_visible_h(void);
  float maxy = gfx_visible_h() - 1;
  // A finger that lands on the bezel is not for the game until it is lifted, even if it slides onto the picture (4d): holding the
  // console, a thumb on the stick touches the glass there, and it counted as a touch on the nearest edge (Hyper, Bomb, Game Start).
  { extern int gfx_on_picture(float, float), ov_is_open(void); static int16_t ig[16]; static int nig; int k = 0;
    for (int i = 0; i < nig; i++) for (uint32_t r = 0; r < td.reportNum; r++) if (td.report[r].id == ig[i]) { ig[k++] = ig[i]; break; }
    nig = k; uint32_t m = 0;
    for (uint32_t r = 0; r < td.reportNum; r++) {
      int id = td.report[r].id, on = 0, no = 0;
      for (int j = 0; j < MAXT; j++) if (g_tp[j].active && g_tp[j].id == id) on = 1;       // it began on the picture: it may go out and come back
      for (int i = 0; i < nig; i++) if (ig[i] == id) no = 1;
      if (!on && !no && !ov_is_open() && !gfx_on_picture(td.report[r].x / 2.0f, td.report[r].y / 2.0f)) { no = 1; if (nig < 16) ig[nig++] = (int16_t)id;
        static uint32_t cnt; if (cnt++ < 10 || !(cnt % 100)) dslogv("touch on the bezel ignored (%d,%d), %u so far", td.report[r].x / 2, td.report[r].y / 2, (unsigned)cnt); }
      if (!no) td.report[m++] = td.report[r];
    }
    td.reportNum = m; }
  int nrep = td.reportNum < MAXT ? td.reportNum : MAXT;
  float rx[MAXT + 1], ry[MAXT + 1]; int rids[MAXT + 1];
  for (int r = 0; r < nrep; r++) {
    float gx, gy; extern void gfx_screen_to_game(float, float, float *, float *);
    gfx_screen_to_game(td.report[r].x / 2.0f, td.report[r].y / 2.0f, &gx, &gy);   // panel 1920x1088 -> 960x544 -> game (rotated in TATE)
    // A finger dragged into the black side areas stays on the nearest edge of the game screen (on the iPhone the
    // finger can never leave the game screen; build 6: the game dropped the drag and needed a new touch).
    if (gx < 0) gx = 0; if (gx > 319) gx = 319; if (gy < 0) gy = 0; if (gy > maxy) gy = maxy;
    rx[r] = gx; ry[r] = gy; rids[r] = td.report[r].id;
  }
  { extern int ov_is_open(void); extern void ov_touch(float, float), gfx_screen_to_panel(float, float, float *, float *);
    static int was_down;
    if (ov_is_open()) {   // the Options menu takes the touches; nothing reaches the game
      if (td.reportNum > 0 && !was_down) { float px, py; gfx_screen_to_panel(td.report[0].x / 2.0f, td.report[0].y / 2.0f, &px, &py); ov_touch(px, py); }
      was_down = td.reportNum > 0; nrep = 0;
    } else was_down = 0; }
  g_fingers = nrep;
  if (nrep > 0) { extern void pad_set_physical(int); pad_set_physical(0); g_pvis = 0; g_pdown = 0; }
  if (g_pdown && nrep < MAXT) { rx[nrep] = g_px; ry[nrep] = g_py; rids[nrep] = 0x10002; nrep++; }
  { extern int pad_wheel(float *, float *); float wx, wy;   // iPhone mode's hyper cannon turned with the stick (pad.c)
    if (nrep < MAXT && pad_wheel(&wx, &wy)) { rx[nrep] = wx; ry[nrep] = wy; rids[nrep] = 0x10003; nrep++; } }
  if (g_syn_frames > 0 && nrep < MAXT + 1) { rx[nrep] = g_syn_x; ry[nrep] = g_syn_y; rids[nrep] = 0x10001; nrep++; g_syn_frames--; }
  for (int r = 0; r < nrep; r++) {
    float gx = rx[r], gy = ry[r];
    int rid = rids[r], slot = -1;
    for (int k = 0; k < MAXT; k++) if (g_tp[k].active && g_tp[k].id == rid) slot = k;
    // a touch that begins on a scroll view (text) drags its content, as on iOS, and does not reach the game
    { extern int ui_scroll_touch(int, float, float);
      if (slot < 0 && rid != 0x10001 && rid < 0x10010 && ui_scroll_touch(rid, gx, gy)) continue; }
    if (slot < 0) {
      for (int k = 0; k < MAXT; k++) if (!g_tp[k].active) { slot = k; break; }
      if (slot < 0) continue;
      Touch *t = (Touch *)objc_alloc(C_Touch, 0);
      { static int nlog; if (nlog < 20) { nlog++; dslogv("touch in game (%d,%d)", (int)gx, (int)gy); } }
      t->phase = PH_BEGAN; t->x = t->px = gx; t->y = t->py = gy; t->ts = cf_now();
      // tapCount: a new touch shortly after the previous one ended, close to it, counts as a double (triple...) tap
      { float dx = gx - last_tap_x, dy = gy - last_tap_y;
        t->taps = (t->ts - last_tap_t < 0.35 && dx * dx + dy * dy < 40 * 40) ? last_taps + 1 : 1; }
      t->view = objc_retain_(ui_touch_target(gx, gy, g_touch_view));   // retained while the touch lasts
      g_tp[slot].active = 1; g_tp[slot].id = rid; g_tp[slot].t = t;
      set_add(began, (id)t);
    } else {
      Touch *t = g_tp[slot].t;
      t->px = t->x; t->py = t->y;
      if (gx != t->x || gy != t->y) { t->x = gx; t->y = gy; t->phase = PH_MOVED; t->ts = cf_now(); set_add(moved, (id)t); }
      else t->phase = PH_STATIONARY;
    }
    seen[slot] = 1;
  }
  for (int k = 0; k < MAXT; k++) if (g_tp[k].active && !seen[k]) {
    Touch *t = g_tp[k].t; t->phase = PH_ENDED; t->ts = cf_now(); set_add(ended, (id)t);
    { extern volatile uint32_t g_touch_ends; g_touch_ends++; }   // (game.c: options are saved a little later)
    last_tap_t = t->ts; last_tap_x = t->x; last_tap_y = t->y; last_taps = t->taps;
    g_tp[k].active = 0; objc_release_((id)t);
  }
  { extern void ui_scroll_frame_end(void); ui_scroll_frame_end(); }
  // every touch of this report (began, moved, stationary and ended) for -[UIEvent allTouches]
  Set *all = set_new();
  for (int k = 0; k < MAXT; k++) if (g_tp[k].active) set_add(all, (id)g_tp[k].t);
  for (uint32_t i = 0; i < ended->n; i++) set_add(all, ended->v[i]);
  g_all = all;
  if (began->n) send_touches("touchesBegan:withEvent:", began);
  if (moved->n) send_touches("touchesMoved:withEvent:", moved);
  if (ended->n) {
    send_touches("touchesEnded:withEvent:", ended);
    for (uint32_t i = 0; i < ended->n; i++) { Touch *t = (Touch *)ended->v[i]; objc_release_(t->view); t->view = NULL; }
  }
  g_all = NULL;
  objc_release_((id)began); objc_release_((id)moved); objc_release_((id)ended); objc_release_((id)all);
}

// ---------------- buttons ----------------
#define ORIENT_FILE GAME_DIR "/orient.txt"
static void orient_save(int o) { SceUID fd = sceIoOpen(ORIENT_FILE, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); if (fd >= 0) { char b[2] = {(char)('0' + o), '\n'}; sceIoWrite(fd, b, 2); sceIoClose(fd); } }
static void orient_load(void) {
  char b[4] = {0}; SceUID fd = sceIoOpen(ORIENT_FILE, SCE_O_RDONLY, 0);
  if (fd >= 0) { sceIoRead(fd, b, 3); sceIoClose(fd); }
  int o = (b[0] >= '0' && b[0] <= '2') ? b[0] - '0' : 0;
  extern void gfx_set_orient(int); gfx_set_orient(o);
  static const char *names[3] = {"YOKO", "TATE 1", "TATE 2"}; dslog("screen: %s (SELECT + L to change)", names[o]);
}
static uint32_t g_buttons; static int g_shot_requested;
// ---- on-screen pointer for menus (physical controls) ----
// The game has no cursor or button navigation of its own (Deathsmiles had one): in menus, pause, Continue, Game Over
// and the epilogue, the left stick / d-pad move a pointer and x is a finger at the pointer (tap; hold and move =
// drag, e.g. to scroll History or move a slider). The pointer is hidden while the touch screen is used.
int input_pointer(float *x, float *y) { *x = g_px; *y = g_py; return g_pvis ? (g_pdown ? 2 : 1) : 0; }
static void pointer_update(int active, uint32_t b, uint32_t pressed, int lx, int ly) {
  static int dpad_frames;
  if (!active) { g_pvis = 0; g_pdown = 0; return; }
  float dx = 0, dy = 0;
  int ax = lx - 128, ay = ly - 128; float m = sqrtf((float)(ax * ax + ay * ay));
  if (m > 28) { float sp = (m - 28) / 100.0f; if (sp > 1) sp = 1; sp = sp * sp * 7.0f + 0.6f; dx = ax / m * sp; dy = ay / m * sp; }
  uint32_t dp = b & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT | SCE_CTRL_UP | SCE_CTRL_DOWN);
  if (dp) {   // d-pad: slow first (precise), faster when held
    float sp = dpad_frames < 12 ? 1.5f : dpad_frames < 40 ? 3.5f : 6.0f; dpad_frames++;
    if (b & SCE_CTRL_LEFT) dx = -sp; if (b & SCE_CTRL_RIGHT) dx = sp; if (b & SCE_CTRL_UP) dy = -sp; if (b & SCE_CTRL_DOWN) dy = sp;
  } else dpad_frames = 0;
  // The first x (or a move) only shows the pointer: build 13, x on the Continue screen chose "Yes" at once (the hidden
  // pointer rested on it). In the pause menu it appears on "Quit" (Resume is START / circle).
  static int swallow;
  if (!g_pvis && (dx || dy || (pressed & SCE_CTRL_CROSS))) {
    extern int pad_game_paused(void);
    extern int pad_place(int, float *, float *);
    if (pad_game_paused()) { pad_place(1, &g_px, &g_py); dx = dy = 0; }   // on QUIT
    g_pvis = 1; swallow = (b & SCE_CTRL_CROSS) != 0; dslogv("controls: pointer shown");
  }
  if (!(b & SCE_CTRL_CROSS)) swallow = 0;
  extern int gfx_visible_h(void);
  g_px += dx; g_py += dy;
  if (g_px < 0) g_px = 0; if (g_px > 319) g_px = 319; if (g_py < 0) g_py = 0; if (g_py > gfx_visible_h() - 1) g_py = gfx_visible_h() - 1;
  int was_down = g_pdown;
  g_pdown = g_pvis && (b & SCE_CTRL_CROSS) && !swallow;
  (void)was_down;
}
void input_poll_buttons(void) {
  SceCtrlData pad; sceCtrlPeekBufferPositive(0, &pad, 1);
  extern int gfx_orient(void);
  // 1.02: in TATE, the Vita's own left stick and d-pad (port 0) are turned with the screen. Ports 1-4 are never turned.
  // Plugins that merge a Bluetooth controller into port 0 cannot be told apart: SELECT + triangle switches it off.
  { extern int ov_tate_rotate(void); int o = gfx_orient();
    if (o && ov_tate_rotate()) {
      // viewer frame from the Vita's: TATE 1 (turned right, d-pad on top): x' = -y, y' = x; TATE 2 (turned left): x' = y, y' = -x
      int ax = pad.lx - 128, ay = pad.ly - 128, nx = o == 1 ? -ay : ay, ny = o == 1 ? ax : -ax;
      nx += 128; ny += 128; pad.lx = nx < 0 ? 0 : nx > 255 ? 255 : nx; pad.ly = ny < 0 ? 0 : ny > 255 ? 255 : ny;
      ax = pad.rx - 128; ay = pad.ry - 128; nx = (o == 1 ? -ay : ay) + 128; ny = (o == 1 ? ax : -ax) + 128;   // the right one too (ship turned in Smartphone Mode)
      pad.rx = nx < 0 ? 0 : nx > 255 ? 255 : nx; pad.ry = ny < 0 ? 0 : ny > 255 ? 255 : ny;
      uint32_t b = pad.buttons, d = 0;
      if (o == 1) { if (b & SCE_CTRL_LEFT) d |= SCE_CTRL_UP; if (b & SCE_CTRL_RIGHT) d |= SCE_CTRL_DOWN;
                    if (b & SCE_CTRL_UP) d |= SCE_CTRL_RIGHT; if (b & SCE_CTRL_DOWN) d |= SCE_CTRL_LEFT; }
      else        { if (b & SCE_CTRL_RIGHT) d |= SCE_CTRL_UP; if (b & SCE_CTRL_LEFT) d |= SCE_CTRL_DOWN;
                    if (b & SCE_CTRL_DOWN) d |= SCE_CTRL_RIGHT; if (b & SCE_CTRL_UP) d |= SCE_CTRL_LEFT; }
      pad.buttons = (b & ~(SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT)) | d;
    } }
  // External controllers that a plugin puts on ports 1-4 (ds34vita / VitaControl / X1Vita, "PS TV way") are merged.
  // Their directions are never turned in TATE: a Bluetooth controller is held upright.
  {
    static SceCtrlPortInfo pi; static int pi_t;
    if (pi_t-- <= 0) { pi_t = 60; if (sceCtrlGetControllerPortInfo(&pi) < 0) memset(&pi, 0, sizeof pi); }   // once a second
    for (int port = 1; port <= 4; port++) {
      if (!pi.port[port]) continue;   // SCE_CTRL_TYPE_UNPAIRED
      SceCtrlData e; if (sceCtrlPeekBufferPositive2(port, &e, 1) < 1) continue;
      pad.buttons |= e.buttons;
      int ex = e.lx - 128, ey = e.ly - 128, vx = pad.lx - 128, vy = pad.ly - 128;
      if (ex * ex + ey * ey > vx * vx + vy * vy) { pad.lx = e.lx; pad.ly = e.ly; }
      ex = e.rx - 128; ey = e.ry - 128; vx = pad.rx - 128; vy = pad.ry - 128;
      if (ex * ex + ey * ey > vx * vx + vy * vy) { pad.rx = e.rx; pad.ry = e.ry; }
      static int seen; if (!seen && (e.buttons || ex * ex + ey * ey > 60 * 60)) { seen = 1; dslog("controls: external controller on port %d", port); }
    }
  }
  uint32_t prev = g_buttons; g_buttons = pad.buttons;
  extern void pad_update(uint32_t, int, int); extern int pad_can_pause(void);
  { uint32_t sc = SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER | SCE_CTRL_SELECT;   // screenshot, also with the Options menu open
    if ((g_buttons & sc) == sc && (prev & sc) != sc) g_shot_requested = 1; }
  { uint32_t gc = SCE_CTRL_SELECT | SCE_CTRL_SQUARE;   // test builds: clock of the GPU during a run, 111 -> 166 -> 222 MHz (gl.c)
    if (DS_VERBOSE && (g_buttons & gc) == gc && (prev & gc) != gc) {
      extern int ov_gpu_clock(void); extern void ov_set_gpu_clock(int), gfx_gpu_apply(void), gfx_toast(const char *);
      int v = ov_gpu_clock(); v = v == 111 ? 166 : v == 166 ? 222 : 111; ov_set_gpu_clock(v); gfx_gpu_apply();
      char t[40]; snprintf(t, sizeof t, "GPU in play: %d MHz", v); gfx_toast(t); dslog("test: %s (SELECT + SQUARE)", t); } }
  // ---- Options menu: SELECT pressed and released alone opens it (SELECT combos keep working) ----
  // Not during CONTINUE? (the game goes on counting) nor in the moments of the play that the game does not let be paused.
  extern int ov_is_open(void), ov_buttons(uint32_t, uint32_t), pad_in_play(void), pad_continue_dialog(void); extern void ov_open(void);
  { uint32_t pr = g_buttons & ~prev; static int clean;
    if (pr & SCE_CTRL_SELECT) clean = !(g_buttons & ~SCE_CTRL_SELECT);
    else if ((g_buttons & SCE_CTRL_SELECT) && (pr & ~SCE_CTRL_SELECT)) clean = 0;
    if (!(g_buttons & SCE_CTRL_SELECT) && (prev & SCE_CTRL_SELECT) && clean && !ov_is_open() && !pad_continue_dialog() && (!pad_in_play() || pad_can_pause())) {
      clean = 0;
      extern void pad_request_pause(void);
      if (pad_can_pause()) pad_request_pause();   // in play: the game is paused first
      ov_open(); g_pvis = 0; g_pdown = 0;
      pad_update(0, 128, 128); return;
    }
    if (ov_is_open()) { ov_buttons(g_buttons, pr); g_pvis = 0; g_pdown = 0; pad_update(0, 128, 128);
      if (!ov_is_open()) g_buttons |= SCE_CTRL_CIRCLE | SCE_CTRL_CROSS;   // the closing press is not used again
      return; }
  }
  extern void pad_request_pause(void), pad_set_physical(int); extern int pad_pointer_mode(void);
  uint32_t pressed = g_buttons & ~prev;
  int ax = pad.lx - 128, ay = pad.ly - 128, bx = pad.rx - 128, by = pad.ry - 128;
  if (!g_fingers && (pressed || ax * ax + ay * ay > 50 * 50 || bx * bx + by * by > 50 * 50)) pad_set_physical(1);   // (a finger on the screen comes first)
  if ((pressed & SCE_CTRL_START) && !(g_buttons & SCE_CTRL_SELECT) && pad_can_pause()) pad_request_pause();
  // Pause, its question, "CONTINUE?" and SKIP (places of their buttons: pad.c):
  //  - pause: START or circle = RESUME; x shows the pointer on QUIT;
  //  - the question: x = YES, circle = NO;  - CONTINUE?: START or x = YES, circle = NO;  - SKIP on screen: START.
  extern int pad_place(int, float *, float *); float tx, ty;
  extern int pad_game_paused(void), pad_quit_dialog(void), pad_continue_dialog(void);
  extern int gfx_zoomed(void); extern void gfx_toast(const char *);
  int sel = (g_buttons & SCE_CTRL_SELECT) != 0, cont = pad_continue_dialog(), quit = pad_quit_dialog();
  if (cont && !sel) {
    if (pressed & (SCE_CTRL_START | SCE_CTRL_CROSS)) { pad_place(2, &tx, &ty); syn_tap(tx, ty, "Continue: START / x = YES"); }
    else if (pressed & SCE_CTRL_CIRCLE) { pad_place(3, &tx, &ty); syn_tap(tx, ty, "Continue: circle = NO"); }
  } else if (quit && !sel) {
    if (pressed & SCE_CTRL_CROSS) { pad_place(2, &tx, &ty); syn_tap(tx, ty, "Quit: x = YES"); }
    else if (pressed & SCE_CTRL_CIRCLE) { pad_place(3, &tx, &ty); syn_tap(tx, ty, "Quit: circle = NO"); }
  } else if ((pressed & (SCE_CTRL_START | SCE_CTRL_CIRCLE)) && !sel && pad_game_paused()) {
    pad_place(0, &tx, &ty); syn_tap(tx, ty, "START / circle = Resume"); g_pvis = 0;
  } else if ((pressed & SCE_CTRL_START) && !sel && pad_place(4, &tx, &ty)) syn_tap(tx, ty, "START = Skip");
  else if (pressed && !sel && gfx_zoomed() && pad_place(4, &tx, &ty)) gfx_toast("START: SKIP");   // its button is on the panel, which the zoom leaves out
  else { extern int pad_results(void); if ((pressed & SCE_CTRL_CROSS) && !sel && pad_results()) syn_tap(160, 240, "Stage results: x = touch"); }
  pointer_update(pad_pointer_mode() && !cont && !quit && !sel, g_buttons, pressed, pad.lx, pad.ly);
  { extern void ui_scroll_update(float, float, float); extern int pad_in_play(void);   // text views: the right stick scrolls
    int pl = pad_in_play(); ui_scroll_update(pl ? 0 : (pad.rx - 128) / 127.0f, pl ? 0 : (pad.ry - 128) / 127.0f, 1 / 60.0f); }
  { extern void pad_right_stick(int, int); pad_right_stick(pad.rx, pad.ry); }
  pad_update(g_buttons, pad.lx, pad.ly);
  // SELECT + R: next bezel. In menus, the next of the menus; in play, the style changes to Manual (bezel.c).
  if ((g_buttons & SCE_CTRL_SELECT) && (pressed & SCE_CTRL_RTRIGGER) && !(g_buttons & SCE_CTRL_LTRIGGER)) {
    extern void gfx_bezel_next(void); extern int gfx_orient(void); if (!gfx_orient()) gfx_bezel_next();   // not in TATE
  }
  // SELECT + triangle (TATE): the Vita's own stick and d-pad turned with the screen or not; kept in options.txt.
  if ((g_buttons & SCE_CTRL_SELECT) && (pressed & SCE_CTRL_TRIANGLE) && gfx_orient()) {
    extern int ov_tate_rotate(void); extern void ov_set_tate_rotate(int), gfx_toast(const char *);
    int v = !ov_tate_rotate(); ov_set_tate_rotate(v);
    gfx_toast(v ? "TATE controls: rotated" : "TATE controls: not rotated");
    dslog("controls: TATE stick and d-pad %s (SELECT + triangle)", v ? "turned with the screen" : "not turned");
  }
  // SELECT + L: YOKO -> TATE 1 (Vita turned right, d-pad up) -> TATE 2 (turned left) -> YOKO; kept in orient.txt.
  if ((g_buttons & SCE_CTRL_SELECT) && (pressed & SCE_CTRL_LTRIGGER) && !(g_buttons & SCE_CTRL_RTRIGGER)) {
    extern int gfx_orient(void); extern void gfx_set_orient(int), gfx_toast(const char *);
    int o = (gfx_orient() + 1) % 3; gfx_set_orient(o); orient_save(o);
    { extern void pad_orient_changed(void); pad_orient_changed(); }
    static const char *names[3] = {"YOKO", "TATE 1", "TATE 2"};
    gfx_toast(names[o]);
    { extern int ov_tate_rotate(void); dslog("screen: %s%s", names[o], !o ? "" : ov_tate_rotate() ? " (Vita stick and d-pad turned with the screen)" : " (Vita stick and d-pad not turned)"); }
  }
}
int input_take_shot_request(void) { int r = g_shot_requested; g_shot_requested = 0; return r; }
void input_announce_controller(void) {}
int ui_cursor_visible(void);

void input_init(void) {
  orient_load(); { extern void ov_init(void); ov_init(); }
  Class_t *O = g_cls_NSObject;
  C_Set = objc_class_new("NSSet", O, sizeof(Set)); objc_class_new("NSMutableSet", C_Set, sizeof(Set));
  class_add(C_Set, "anyObject", Set_any); class_add(C_Set, "count", Set_count); class_add(C_Set, "allObjects", Set_all);
  class_add(C_Set, "containsObject:", Set_contains); class_add(C_Set, "member:", Set_contains);
  class_add(C_Set, "countByEnumeratingWithState:objects:count:", Set_enum); class_add(C_Set, "dealloc", Set_dealloc);
  class_add_meta(C_Set, "set", Set_newAuto); class_add(C_Set, "addObject:", Set_addObj);
  C_Touch = objc_class_new("UITouch", O, sizeof(Touch));
  class_add(C_Touch, "locationInView:", Touch_loc); class_add(C_Touch, "previousLocationInView:", Touch_prev);
  class_add(C_Touch, "phase", Touch_phase); class_add(C_Touch, "tapCount", Touch_taps);
  class_add(C_Touch, "timestamp", Touch_ts); class_add(C_Touch, "view", Touch_view);
  C_Event = objc_class_new("UIEvent", O, sizeof(Event));
  class_add(C_Event, "allTouches", Event_all); class_add(C_Event, "touchesForView:", Event_forView);
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
}
