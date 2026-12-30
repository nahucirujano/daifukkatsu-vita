// Options menu (port menu): opened by pressing and releasing SELECT alone. Styled after the "Controller (1P)"
// screen of the Xbox 360 Mushihimesama Futari (black panel, thin gold frame, white text, yellow selection, button
// icons in a column on the right, Default Setting / EXIT apart at the bottom).
// The panel is drawn on the CPU into an RGBA image (only when something changes) and shown by gl.c, upright in
// YOKO and in TATE. Settings are kept in ux0:data/daifukkatsu/options.txt.
// Resurrection: the six buttons of the ship (Hyper has its own) and the style of the bezels. The game's options stay in its own menu.
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include "ds.h"
#include "font.h"
#include "bezel.h"
#include "music.h"

#define MENU_H 524
#define PW 440   // panel size
#define PH MENU_H
void ov_size(int *w, int *h) { *w = PW; *h = PH; }
// UNLOCK ALL (pad.c): in the menus everything is open; save.dat keeps what was really reached.
static int g_unlock;
int ov_unlock_all(void) { return g_unlock; }
// GRAPHICS (texcache.c, gl.c): 1 = SD, the pictures of the SD version, at the resolution of the arcade. They have to be on the memory card.
static int g_graph; extern int tc_sd_ready(void);
int ov_graphics(void) { return g_graph; }
// WAIT CONTROL (waitctl.c): the slowdowns of the arcade, with its own numbers. Off: always at full speed.
static int g_waitc;
int ov_wait_control(void) { return g_waitc; }
// DENSITY (density.c): 1 = up to 1,500 bullets at the same time, as in the arcade; 0 = 500, as in the iPhone version. Only from the
// menus: a run is played whole with one of them, and its record says with which (records.c).
static int g_dens; extern int pad_run_active(void);
int ov_density(void) { return g_dens; }
static int in_run(void) { return g_base && pad_run_active(); }
// OPERATOR (records.c): 1 = Japanese voices with the English texts. The code of the game is changed when it starts.
static int g_oper, g_oper0 = -1;
int ov_operator(void) { if (g_oper0 < 0) g_oper0 = g_oper; return g_oper; }

enum { A_SHOT, A_BOMB, A_RAPID, A_AUTO, A_CHANGE, A_HYPER, NACT };
static const uint32_t g_def_btn[NACT] = {SCE_CTRL_CROSS, SCE_CTRL_CIRCLE, SCE_CTRL_SQUARE, SCE_CTRL_TRIANGLE, SCE_CTRL_RTRIGGER, SCE_CTRL_LTRIGGER};
static uint32_t g_btn[NACT];
// (No FRAME DELAY and no GAME SPEED in this game: the user's decision. 60 pictures per second, at most one waiting for the display.)
// MUSIC (music.c): other versions of the music that the game calls "Arcade". A soundtrack that is not on the memory card is not offered;
// the choice saved in options.txt is kept for when it is.
static int g_music; static const char *const g_mus_name[MUS_SETS] = {"game", "arcade_hq", "black_label", "bl_arrange", "reignite"}, *const g_mus_label[MUS_SETS] = {"GAME", "ARCADE HQ", "BLACK LABEL", "BL ARRANGE", "REIGNITE"};
int ov_music(void) { return mus_have(g_music) ? g_music : MUS_GAME; }
extern int pad_sound_smartphone(void);
static int g_changed;
static void music_step(int d) {
  int m = ov_music(); do m = (m + d + MUS_SETS) % MUS_SETS; while (!mus_have(m));
  if (m != ov_music()) { g_music = m; g_changed = 1; } dslog("options: music %s", g_mus_name[ov_music()]);
}
static const uint32_t ASSIGNABLE = SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_SQUARE | SCE_CTRL_TRIANGLE | SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER;
#define CFG GAME_DIR "/options.txt"
#define CFG_OLD GAME_DIR "/controls.txt"   // up to 1.0 (renamed with the menu in 1.01)

uint32_t ov_btn(int a) { return a >= 0 && a < NACT ? g_btn[a] : 0; }

static const struct { const char *name; uint32_t b; } g_names[] = {
  {"CROSS", SCE_CTRL_CROSS}, {"CIRCLE", SCE_CTRL_CIRCLE}, {"SQUARE", SCE_CTRL_SQUARE}, {"TRIANGLE", SCE_CTRL_TRIANGLE},
  {"L", SCE_CTRL_LTRIGGER}, {"R", SCE_CTRL_RTRIGGER}, {"NONE", 0}};
static const char *g_keys[NACT] = {"shot", "bomb", "rapid_shot", "auto_shot", "shot_change", "hyper"};
static const char *bname(uint32_t b) { for (unsigned i = 0; i < sizeof g_names / sizeof g_names[0]; i++) if (g_names[i].b == b) return g_names[i].name; return "NONE"; }
static void defaults(void) { memcpy(g_btn, g_def_btn, sizeof g_btn); g_music = 0; g_bz_style = BZ_RESURRECTION; g_oper = 0; g_graph = 0; g_waitc = 0; if (!in_run()) g_dens = 0; }
// Test builds keep their saves apart (Documents_test, a copy of the real ones the first time): their cheats never touch the real ones.
int ov_test_any(void) { return !PORT_RELEASE; }
extern int cheat_get(int); extern void cheat_next(int); extern const char *cheat_value(int);    // cheats.c: 0 no damage, 1 2nd loop, 2 start; not saved
// TATE: the Vita's own left stick and d-pad are turned with the screen (Futari 1.02). SELECT + triangle switches it off
// for Bluetooth plugins that merge the controller into the Vita's own buttons (port 0). tate_controls=rotated|upright
static int g_tate_rot = 1;
int ov_tate_rotate(void) { return g_tate_rot; }
static int g_gpu = 222;   // GPU clock during a run (gl.c): 111, 166 or 222 MHz
int ov_gpu_clock(void) { return PORT_RELEASE ? 222 : g_gpu; }      // SELECT + square changes it in the test builds
static void cfg_save(void);
void ov_set_gpu_clock(int v) { g_gpu = v; cfg_save(); }
void ov_set_tate_rotate(int v) { g_tate_rot = v ? 1 : 0; cfg_save(); }
void ov_save(void) { cfg_save(); }
static void cfg_save(void) {
  SceUID fd = sceIoOpen(CFG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); if (fd < 0) return;
  char o[1024]; int n = 0;
  for (int a = 0; a < NACT; a++) n += snprintf(o + n, sizeof o - n, "%s=%s\n", g_keys[a], bname(g_btn[a]));
  n += snprintf(o + n, sizeof o - n, "music=%s\n", g_mus_name[g_music]);
  n += bz_options_write(o + n, sizeof o - n);
  n += snprintf(o + n, sizeof o - n, "graphics=%s\n", g_graph ? "sd" : "hd");
  n += snprintf(o + n, sizeof o - n, "wait_control=%s\n", g_waitc ? "on" : "off");
  n += snprintf(o + n, sizeof o - n, "density=%s\n", g_dens ? "arcade" : "iphone");
  n += snprintf(o + n, sizeof o - n, "operator=%s\n", g_oper ? "japanese" : "english");
  n += snprintf(o + n, sizeof o - n, "unlock_all=%s\n", g_unlock ? "on" : "off");
  if (!PORT_RELEASE) n += snprintf(o + n, sizeof o - n, "gpu_clock=%d\n", g_gpu);
  n += snprintf(o + n, sizeof o - n, "tate_controls=%s\n", g_tate_rot ? "rotated" : "upright");
  sceIoWrite(fd, o, n); sceIoClose(fd);
}
void ov_init(void) {
  static int done; if (done) return; done = 1;   // files_init needs the test options (save folder) before input_init
  defaults();
  char b[1024] = {0}; SceUID fd = sceIoOpen(CFG, SCE_O_RDONLY, 0); int migrated = 0;
  if (fd < 0 && (fd = sceIoOpen(CFG_OLD, SCE_O_RDONLY, 0)) >= 0) migrated = 1;   // settings of 1.0 are kept
  if (fd >= 0) {
    sceIoRead(fd, b, sizeof b - 1); sceIoClose(fd);
    for (char *l = b; l && *l; ) {
      char k[32], v[32];
      if (sscanf(l, " %31[^=]=%31s", k, v) == 2) {
        if (bz_option(k, v)) { l = strchr(l, '\n'); if (l) l++; continue; }
        if (!strcmp(k, "music")) for (int i = 0; i < MUS_SETS; i++) if (!strcmp(v, g_mus_name[i])) g_music = i;
        if (!strcmp(k, "graphics")) g_graph = !strcmp(v, "sd");
        if (!strcmp(k, "wait_control")) g_waitc = !strcmp(v, "on");
        if (!strcmp(k, "density")) g_dens = !strcmp(v, "arcade");
        if (!strcmp(k, "operator")) g_oper = !strcmp(v, "japanese");
        if (!strcmp(k, "unlock_all")) g_unlock = !strcmp(v, "on");
        if (!strcmp(k, "gpu_clock")) { int c = atoi(v); if (c == 111 || c == 166 || c == 222) g_gpu = c; }
        if (!strcmp(k, "tate_controls")) g_tate_rot = strcmp(v, "upright") != 0;
        for (int a = 0; a < NACT; a++) if (!strcmp(k, g_keys[a]))
          for (unsigned i = 0; i < sizeof g_names / sizeof g_names[0]; i++) if (!strcmp(v, g_names[i].name)) g_btn[a] = g_names[i].b;
      }
      l = strchr(l, '\n'); if (l) l++;
    }
  }
  if (!strstr(b, "bezel_style=")) cfg_save();      // the lines of the bezels are there to be changed by hand (until the Options menu)
  if (ov_test_any()) dslog("test build: the saves go to Documents_test, the real ones are not touched");
  if (migrated) { cfg_save(); sceIoRemove(CFG_OLD); dslog("options: controls.txt of 1.0 moved to options.txt"); }
  dslog("controls: shot %s, bomb %s, rapid shot %s, auto shot %s, shot change %s, hyper %s, music %s",
        bname(g_btn[0]), bname(g_btn[1]), bname(g_btn[2]), bname(g_btn[3]), bname(g_btn[4]), bname(g_btn[5]), g_mus_label[g_music]);
}

// ---- state ----
static int g_open, g_sel, g_wait, g_dirty = 1;
enum { R_SHOT, R_BOMB, R_RAPID, R_AUTO, R_CHANGE, R_HYPER, R_GRAPH, R_WAITC, R_DENS, R_MUSIC, R_STYLE, R_OPER, R_UNLOCK,
#if !PORT_RELEASE
       R_CH0, R_CH1, R_CH2,
#endif
       R_DEF, R_BACK, NROW };   // the first ones as A_SHOT...
int ov_is_open(void) { return g_open; }
void ov_open(void) { if (!g_open) { g_open = 1; g_sel = 0; g_wait = 0; g_dirty = 1; g_changed = 0; dslog("options menu: open"); } }
static void ov_close(void) { g_open = 0; g_wait = 0; if (g_changed) cfg_save(); dslog("options menu: closed%s", g_changed ? " (saved)" : ""); }
static void assign(int a, uint32_t b) {
  for (int o = 0; o < NACT; o++) if (o != a && g_btn[o] == b) g_btn[o] = g_btn[a];   // swap with the action that had it
  g_btn[a] = b; g_changed = 1;
  dslog("options: shot %s, bomb %s, rapid shot %s, auto shot %s, shot change %s, hyper %s", bname(g_btn[0]), bname(g_btn[1]), bname(g_btn[2]), bname(g_btn[3]), bname(g_btn[4]), bname(g_btn[5]));
}
static void style_step(int d) {   // seen at once beside the menu, if it was opened during the play
  g_bz_style = (g_bz_style + d + BZ_STYLES) % BZ_STYLES; g_changed = 1; dslog("options: bezel style %s", bz_style_id(g_bz_style));
}
static void activate(int row) {
  if (row <= R_HYPER) { g_wait = 1; }
  else if (row == R_STYLE) style_step(1);
  else if (row == R_MUSIC) music_step(1);
  else if (row == R_GRAPH) { if (g_graph || tc_sd_ready()) { g_graph = !g_graph; g_changed = 1; } dslog("options: graphics %s%s", g_graph ? "SD" : "HD", tc_sd_ready() ? "" : " (the SD ones are not installed)"); }
  else if (row == R_WAITC) { g_waitc = !g_waitc; g_changed = 1; dslog("options: wait control %s", g_waitc ? "on" : "off"); }
  else if (row == R_DENS) { if (!in_run()) { g_dens = !g_dens; g_changed = 1; dslog("options: density %s", g_dens ? "arcade" : "iphone"); } }
  else if (row == R_OPER) { g_oper = !g_oper; g_changed = 1; dslog("options: operator %s, from the next start of the game", g_oper ? "japanese" : "english"); }
  else if (row == R_UNLOCK) { g_unlock = !g_unlock; g_changed = 1; dslog("options: unlock all %s", g_unlock ? "on" : "off"); }
#if !PORT_RELEASE
  else if (row >= R_CH0 && row <= R_CH2) cheat_next(row - R_CH0);
#endif
  else if (row == R_DEF) { defaults(); g_changed = 1; }
  else if (row == R_BACK) ov_close();
  g_dirty = 1;
}
// Buttons while the menu is open (raw Vita buttons, not turned in TATE). Returns 1: the input was used here.
int ov_buttons(uint32_t held, uint32_t pressed) {
  if (!g_open) return 0;
  static int rep;
  if (held & SCE_CTRL_SELECT) return 1;   // SELECT combos (screenshot) are not menu input
  if (g_wait) {
    uint32_t b = pressed & ASSIGNABLE;
    if (b) { b &= -b; assign(g_sel, b); g_wait = 0; g_dirty = 1; }
    return 1;
  }
  uint32_t ud = held & (SCE_CTRL_UP | SCE_CTRL_DOWN);
  int step = 0;
  if (pressed & SCE_CTRL_UP) step = -1; else if (pressed & SCE_CTRL_DOWN) step = 1;
  else if (ud && ++rep > 20 && rep % 5 == 0) step = (held & SCE_CTRL_UP) ? -1 : 1;
  if (!ud) rep = 0;
  if (step) { g_sel = (g_sel + step + NROW) % NROW; g_dirty = 1; }
  if ((pressed & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT)) && g_sel == R_STYLE) { style_step(pressed & SCE_CTRL_LEFT ? -1 : 1); g_dirty = 1; }
  if ((pressed & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT)) && g_sel == R_MUSIC) { music_step(pressed & SCE_CTRL_LEFT ? -1 : 1); g_dirty = 1; }
  if ((pressed & (SCE_CTRL_LEFT | SCE_CTRL_RIGHT)) && (g_sel == R_UNLOCK || g_sel == R_OPER || g_sel == R_GRAPH || g_sel == R_WAITC || g_sel == R_DENS)) activate(g_sel);
  if (pressed & SCE_CTRL_CROSS) activate(g_sel);
  else if (pressed & SCE_CTRL_CIRCLE) { ov_close(); g_dirty = 1; }
  return 1;
}
// Touch on the panel (panel coordinates): a row is selected and used, as with x.
#define ROW_Y0 62
#define ROW_H (PORT_RELEASE ? 26 : 22)       // the test builds have three more rows
static int row_y(int r) { return r < R_DEF ? ROW_Y0 + r * ROW_H : ROW_Y0 + R_DEF * ROW_H + 18 + (r - R_DEF) * ROW_H; }
void ov_touch(float px, float py) {
  if (!g_open || px < 0 || py < 0 || px >= PW || py >= PH) return;
  for (int r = 0; r < NROW; r++) if (py >= row_y(r) - 4 && py < row_y(r) + ROW_H - 4) {
    if (g_wait) return;
    g_sel = r; activate(r); return;
  }
}

// ---- drawing (CPU, RGBA) ----
static uint8_t *g_px;
static void put(int x, int y, int r, int g, int b, float a) {
  if (x < 0 || y < 0 || x >= PW || y >= PH || a <= 0) return;
  uint8_t *p = g_px + (y * PW + x) * 4; if (a > 1) a = 1;
  p[0] = p[0] + (r - p[0]) * a; p[1] = p[1] + (g - p[1]) * a; p[2] = p[2] + (b - p[2]) * a; p[3] = 255;
}
static float seg_d(float px, float py, float ax, float ay, float bx, float by) {
  float dx = bx - ax, dy = by - ay, t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
  if (t < 0) t = 0; if (t > 1) t = 1; float ex = ax + t * dx - px, ey = ay + t * dy - py; return sqrtf(ex * ex + ey * ey);
}
// PlayStation-style button: dark disc with the coloured symbol (shoulder buttons: grey rounded key with the letter)
static void icon(int cx, int cy, uint32_t b) {
  if (b == SCE_CTRL_LTRIGGER || b == SCE_CTRL_RTRIGGER) {
    for (int y = cy - 11; y <= cy + 11; y++) for (int x = cx - 16; x <= cx + 16; x++) {
      float dx = fabsf(x - cx) - 10, dy = fabsf(y - cy) - 5, d = sqrtf(fmaxf(dx, 0) * fmaxf(dx, 0) + fmaxf(dy, 0) * fmaxf(dy, 0)) - 6;
      put(x, y, 200, 200, 205, 0.5f - d);
    }
    font_draw(g_px, PW, PH, PW * 4, b == SCE_CTRL_LTRIGGER ? "L" : "R", cx - 16, cy - 12, 32, 18, 0x303030FF, 1, 32, 1);
    return;
  }
  int r = 13, cr = 255, cg = 255, cb = 255;
  if (b == SCE_CTRL_CROSS) { cr = 120; cg = 160; cb = 255; } else if (b == SCE_CTRL_CIRCLE) { cr = 255; cg = 95; cb = 95; }
  else if (b == SCE_CTRL_SQUARE) { cr = 235; cg = 130; cb = 210; } else if (b == SCE_CTRL_TRIANGLE) { cr = 60; cg = 220; cb = 175; }
  for (int y = cy - r - 1; y <= cy + r + 1; y++) for (int x = cx - r - 1; x <= cx + r + 1; x++) {
    float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
    put(x, y, 230, 230, 230, r + 0.5f - d);          // light rim
    put(x, y, 35, 35, 40, r - 1.5f - d);             // dark disc
    float s = 1e9f;
    if (b == SCE_CTRL_CROSS) s = fminf(seg_d(x, y, cx - 6, cy - 6, cx + 6, cy + 6), seg_d(x, y, cx - 6, cy + 6, cx + 6, cy - 6));
    else if (b == SCE_CTRL_CIRCLE) s = fabsf(d - 6.5f);
    else if (b == SCE_CTRL_SQUARE) { float ax = fabsf(x - cx), ay = fabsf(y - cy); s = fabsf(fmaxf(ax, ay) - 5.5f); }
    else if (b == SCE_CTRL_TRIANGLE) { float t0x = cx, t0y = cy - 7, t1x = cx - 7, t1y = cy + 5, t2x = cx + 7, t2y = cy + 5;
      s = fminf(seg_d(x, y, t0x, t0y, t1x, t1y), fminf(seg_d(x, y, t1x, t1y, t2x, t2y), seg_d(x, y, t2x, t2y, t0x, t0y))); }
    if (s < 1e8f) put(x, y, cr, cg, cb, 2.0f - s);
  }
}
// spaced capitals, like the original menus
static void text(const char *t, int x, int y, float size, uint32_t rgba, int spacing) {
  char c[2] = {0, 0};
  for (; *t; t++) {
    c[0] = *t; float w, h; font_measure(c, size, 1000, 1, &w, &h);
    if (*t == ' ') w = size * 0.45f;
    font_draw(g_px, PW, PH, PW * 4, c, x + 1, y + 2, 0, size, 0x00000090, 0, 1000, 1);   // shadow
    font_draw(g_px, PW, PH, PW * 4, c, x, y, 0, size, rgba, 0, 1000, 1);
    x += (int)w + spacing;
  }
}
static int text_w(const char *t, float size, int spacing) {   // width of text() output
  char c[2] = {0, 0}; int x = 0;
  for (; *t; t++) { c[0] = *t; float w, h; font_measure(c, size, 1000, 1, &w, &h); if (*t == ' ') w = size * 0.45f; x += (int)w + spacing; }
  return x - spacing;
}
static void frame_panel(void) {
  // black panel with a thin gold double frame and small rounded corners (Xbox 360 Futari menus)
  for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) {
    float cx = fminf(x, PW - 1 - x), cy = fminf(y, PH - 1 - y);
    float e = (cx < 8 && cy < 8) ? 8 - sqrtf((8 - cx) * (8 - cx) + (8 - cy) * (8 - cy)) : fminf(cx, cy);   // distance to the edge
    uint8_t *p = g_px + (y * PW + x) * 4;
    // outside the rounded box: fully transparent (the bezel or the game shows through); the rounded edge is
    // antialiased (coverage from the distance), so no jagged or coloured remains at the corners
    float cov = e + 0.5f; if (cov <= 0) { p[0] = p[1] = p[2] = p[3] = 0; continue; } if (cov > 1) cov = 1;
    if (e < 0) e = 0;
    p[0] = p[1] = p[2] = 6; p[3] = 245;
    float shade = 0.75f + 0.25f * (1 - (float)y / PH);   // gold a bit brighter at the top
    if (e < 3.2f) { float k = e < 1 ? 0.55f : 1.0f; p[0] = 196 * k * shade; p[1] = 160 * k * shade; p[2] = 92 * k * shade; p[3] = 255; }
    else if (e >= 5 && e < 6.2f) { p[0] = 150 * shade; p[1] = 120 * shade; p[2] = 66 * shade; p[3] = 245; }
    p[3] = (uint8_t)(p[3] * cov + 0.5f);
  }
}
static void render_menu(void) {
  uint32_t W = 0xEDEDEDFF, Y = 0xFFE628FF, G = 0x9A9A9AFF;
  text("Options", 26, 20, 17, W, 1);
  static const char *const lab[NROW] = {"SHOT / LASER", "BOMB", "RAPID SHOT", "AUTO SHOT ON/OFF", "SHOT CHANGE", "HYPER", "GRAPHICS", "WAIT CONTROL", "DENSITY", "MUSIC", "WALLPAPER", "OPERATOR", "UNLOCK ALL",
#if !PORT_RELEASE
                                        "TEST: NO DAMAGE", "TEST: 2ND LOOP", "TEST: START AT",
#endif
                                        "Default Setting", "EXIT"};
  static const char *const about[NROW] = {"Tap: shot. Hold: laser", "Bomb. Power style: change of shot", "Shot while it is held",
    "Automatic shot on or off", "Automatic shot: shot or laser", "Hyper, if the game has it in Manual"};
  for (int r = 0; r < NROW; r++) {
    int y = row_y(r);
    text(lab[r], 26, y, 17, r == g_sel ? Y : W, 1);
    if (r <= R_HYPER) {
      int ix = PW - 52;
      if (g_wait && r == g_sel) text("?", ix - 5, y, 17, Y, 0);
      else if (g_btn[r]) icon(ix, y + 10, g_btn[r]);
      else text("-", ix - 4, y, 17, G, 0);
    } else if (r == R_STYLE || r == R_UNLOCK || r == R_OPER || r == R_GRAPH || r == R_WAITC || r == R_DENS || r == R_MUSIC) {
      const char *v = r == R_GRAPH ? (g_graph && tc_sd_ready() ? "SD" : "HD") : r == R_MUSIC ? g_mus_label[ov_music()] : r == R_WAITC ? (g_waitc ? "ON" : "OFF") : r == R_DENS ? (g_dens ? "ARCADE" : "IPHONE") : r == R_OPER ? (g_oper ? "JAPANESE" : "ENGLISH") : r == R_UNLOCK ? (g_unlock ? "ON" : "OFF") : (const char *[]){"RESURRECTION", "REIGNITE 1", "REIGNITE 2", "MANUAL"}[g_bz_style];
      text(v, PW - 36 - text_w(v, 17, 1), y, 17, r == R_DENS && in_run() ? G : r == g_sel ? Y : W, 1);
    }
  }
#if !PORT_RELEASE
  for (int i = 0; i < 3; i++) { const char *v = cheat_value(i); text(v, PW - 36 - text_w(v, 17, 1), row_y(R_CH0 + i), 17, g_sel == R_CH0 + i ? Y : W, 1); }
#endif
  const char *help = g_wait ? "Press the button for this action" : g_sel <= R_HYPER ? about[g_sel] :
                     g_sel == R_STYLE ? (g_bz_style == BZ_MANUAL ? "SELECT + R in play: next bezel" : "Changes with the stage") :
                     g_sel == R_GRAPH ? (tc_sd_ready() ? "SD: the arcade's resolution in play" : "SD: its files are not installed") :
                     g_sel == R_MUSIC ? (!mus_have(MUS_ARCADE) && !mus_have(MUS_BL) && !mus_have(MUS_BLARR) && !mus_have(MUS_REIGNITE) ? "Its files are not installed" :
                                         ov_music() && pad_sound_smartphone() ? "Not heard: game's Sound is Smartphone" : "Replaces the game's Arcade music") :
                     g_sel == R_WAITC ? "On: the slowdowns of the arcade" :
                     g_sel == R_DENS ? (in_run() ? "It cannot be changed during a run" : g_dens ? "Arcade Mode only. 1500 bullets: harder" : "Arcade Mode only. 500 bullets, as on iPhone") :
                     g_sel == R_OPER ? (g_oper0 >= 0 && g_oper != g_oper0 ? "Close and open the game to hear it" : "Voices only: texts stay in English") :
                     g_sel == R_UNLOCK ? "Every stage, loop and Hibachi" :
#if !PORT_RELEASE
                     g_sel == R_CH0 ? "The hits on the ship are ignored" : g_sel == R_CH1 ? "The one after Stage 5 of the 1st loop" : g_sel == R_CH2 ? "Where a new run begins (not Practice)" :
#endif
                     "X: OK   O: back";
  text(help, 26, PH - 34, 14, G, 1);
}

static void render(void) {
  if (!g_px) g_px = malloc(PW * PH * 4);
  frame_panel();
  render_menu();
}
const uint8_t *ov_pixels(int *w, int *h, int *dirty) {
  *dirty = 0;
  if (!g_open) { *w = PW; *h = PH; return NULL; }
  if (g_dirty) { render(); g_dirty = 0; *dirty = 1; }
  *w = PW; *h = PH;
  return g_px;
}
