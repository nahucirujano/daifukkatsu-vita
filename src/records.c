// Records by difficulty, and the Japanese Operator (build 4a).
//
// The game keeps one record for each ship (Smartphone Mode, Hibachi included) and one for each ship and style (Arcade Mode). It stores
// with it how far the run got (stage, loop, boss, hidden route), but not the difficulty, and a score made with continues takes the place
// of a clean one. The port keeps its own tables, 2 densities x 3 difficulties x 13, in GAME_DIR/Documents/records.dat:
//  - only the first credit counts (user): it is taken when CONTINUE? is answered, before the continue is used, and at the ending;
//    as in the game, not in Arcade Practice and not when the player leaves the run from the pause menu;
//  - Local Score shows the table of one difficulty, drawn by the game's own code: its arrays are filled with ours. L / R change the
//    difficulty (a short message says it when the screen opens) and the title has its name: "ARCADE NORMAL";
//  - DENSITY (5d) has separate tables, as it changes the game: Triangle goes from one to the other, and a dot in the title tells which
//    one is shown, white IPHONE, red ARCADE. The records of the builds before it are of IPHONE. Only in Arcade Mode: the option does
//    nothing in Smartphone Mode, which has one set of tables (that of IPHONE), without dot;
//  - the HI-SCORE of the play is the one of that ship, style, difficulty and density.
// save.dat goes on being written by the game as always, with its own rules.
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <math.h>
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include "objc.h"
#include "ds.h"
#define G16(a) (*(volatile int16_t *)G(a))
#define A_MANAGER    0x929bbc    // GameManager: +0x54 state, +0x56 screen of the menus, +0x5c stage, +0x64 loop, +0x6c boss, +0x134 demo, +0x184 route
#define A_PLAYER     0x92b3d0    // GMGetPlayerControl(g_Manager, 0): +9 ship, +0xa style, +0x2c score (BCD), +0x50 continues
#define A_GAMEMODE   0x40cccc    // 0 Smartphone, 1 Arcade
#define A_PRACTICE   0x40ccea
#define A_OPDIFFIC   0x651bd8    // 0 NOVICE, 1 NORMAL, 2 HARD
#define A_TITLEDISP  0x651b18    // 10 = Local Score
#define A_ACTIVE     0x651b1c    // what was touched in the screen, -1 = nothing yet
#define A_TITLE_AR   0x39ce98    // the title of Local Score, 19 letters (sprites, 0 = space): ARCADE MODE RANKING
#define A_TITLE_IP   0x39cee4    // the same with SMARTPHONE, one picture on the first six places
#define A_SYSHIBACHI 0x651e08
// the arrays that Local Score draws: 0-3 Smartphone Mode by ship, then Arcade Mode, 3 styles for each ship
#define A_R_SCORE    0x651c9c    // int64
#define A_R_STAGE    0x651d04
#define A_R_ROUND    0x651d38
#define A_R_AREA     0x651d6c
#define A_R_EX       0x651da0
#define A_R_CONT     0x651dd4
enum { NB = 2, ND = 3, NR = 13, NT = 19 };
extern int ov_test_any(void), ov_unlock_all(void), ov_operator(void), ov_is_open(void), ov_density(void);
extern void gfx_toast(const char *);

// As the game's fields; date: Unix time. ex: bit 0 hidden route; from bit 8, the continues used afterwards in the same run (0 in 4a).
typedef struct { uint64_t score; int32_t stage, round, area, ex; int64_t date; } Rec;
_Static_assert(sizeof(Rec) == 32, "record size");
static struct { char magic[4]; uint32_t ver; Rec r[NB][ND][NR]; uint32_t sum, pad; } F;      // version 2 (5d)
typedef struct { char magic[4]; uint32_t ver; Rec r[ND][NR]; uint32_t sum, pad; } File1;     // version 1 (4a-5c): one density
static int g_loaded, g_view, g_dview, g_seen, g_step, g_swap, g_hib;
static Rec *g_run;                                                 // the record made by the run that is being played
static const char *const g_bn[NB] = {"iPhone density", "arcade density"};
static const char *const g_dn[ND] = {"NOVICE", "NORMAL", "HARD"};

static uint32_t sum_of(const void *q, unsigned n) { uint32_t h = 2166136261u; const uint8_t *p = q; for (unsigned i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u; return h; }
static int smartphone(void) { return G32(A_GAMEMODE) == 0; }          // that mode always has the bullets of the iPhone: one set of tables
static int density(void) { return ov_density() && !smartphone() ? 1 : 0; }
static const char *path(void) { return ov_test_any() ? GAME_DIR "/Documents_test/records.dat" : GAME_DIR "/Documents/records.dat"; }
static void name(char *o, size_t n, int i) {
  if (i < 4) snprintf(o, n, "Smartphone, %s", (const char *[]){"Type-A", "Type-B", "Type-C", "Hibachi"}[i]);
  else snprintf(o, n, "Arcade, Type-%c %s", 'A' + (i - 4) / 3, (const char *[]){"Bomb", "Power", "Strong"}[(i - 4) % 3]);
}
static void cut(char *o, size_t n, const Rec *r) {
  snprintf(o, n, "%d-%d%s%s%s", (int)r->round + 1, (int)r->stage + 1, r->area ? r->area == 2 ? " last boss" : " boss" : "", r->stage >= 5 ? " (past stage 5)" : "", r->ex & 1 ? ", hidden route" : "");
}
static const char *put_file(const char *to, const void *data, int size) {   // whole, or the old one stays
  static char tmp[96]; snprintf(tmp, sizeof tmp, "%s.tmp", to);
  SceUID fd = sceIoOpen(tmp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); int n = -1;
  if (fd >= 0) { n = sceIoWrite(fd, data, size); sceIoClose(fd); }
  if (n != size) { dslog("[error] records: could not write %s (%#x) [memory card full?]", tmp, (unsigned)(fd < 0 ? fd : n)); return "write"; }
  sceIoRemove(to); int r = sceIoRename(tmp, to); if (r < 0) { dslog("[error] records: rename failed (%#x)", (unsigned)r); return "rename"; }
  return NULL;
}
static void store(void) {
  F.sum = sum_of(F.r, sizeof F.r);
  sceIoMkdir(ov_test_any() ? GAME_DIR "/Documents_test" : GAME_DIR "/Documents", 0777);
  put_file(path(), &F, sizeof F);
}
static void load(void) {
  if (g_loaded) return; g_loaded = 1;
  SceUID fd = sceIoOpen(path(), SCE_O_RDONLY, 0); int n = -1;
  if (fd >= 0) { n = sceIoRead(fd, &F, sizeof F); sceIoClose(fd); }
  if (n == sizeof(File1) && !memcmp(F.magic, "DFKR", 4) && F.ver == 1) {       // of a build before 5d: they are the records of IPHONE
    static File1 o; memcpy(&o, &F, sizeof o);
    if (o.sum == sum_of(o.r, sizeof o.r)) {
      char old[96]; snprintf(old, sizeof old, "%s.v1", path());
      memset(&F, 0, sizeof F); memcpy(F.magic, "DFKR", 4); F.ver = 2; memcpy(F.r[0], o.r, sizeof o.r);
      if (!put_file(old, &o, sizeof o)) { store(); dslog("records: file of a build before 5d, its records go to the IPHONE table (copy: records.dat.v1)"); }
      n = sizeof F; F.sum = sum_of(F.r, sizeof F.r);
    }
  }
  if (n != sizeof F || memcmp(F.magic, "DFKR", 4) || F.ver != 2 || F.sum != sum_of(F.r, sizeof F.r)) {
    if (fd >= 0) { char bad[96]; snprintf(bad, sizeof bad, "%s.bad", path()); sceIoRemove(bad); sceIoRename(path(), bad); }
    memset(&F, 0, sizeof F); memcpy(F.magic, "DFKR", 4); F.ver = 2;
    dslog("records: %s, the tables start empty", fd < 0 ? "no records.dat yet" : "[warning] records.dat not valid (kept as records.dat.bad)");
    return;
  }
  for (int b = 0; b < NB; b++) for (int d = 0; d < ND; d++) for (int i = 0; i < NR; i++) if (F.r[b][d][i].score) {
    char a[40], c[80]; name(a, sizeof a, i); cut(c, sizeof c, &F.r[b][d][i]);
    dslog("records: %s, %s, %s = %llu, %s", g_bn[b], g_dn[d], a, (unsigned long long)F.r[b][d][i].score, c); }
}
static int difficulty(void) { int d = G32(A_OPDIFFIC); return d < 0 || d >= ND ? 1 : d; }
static int slot(uint32_t mode, uint32_t ship, uint32_t style) { return mode == 0 ? (ship < 4 ? (int)ship : -1) : mode == 1 && ship < 3 && style < 3 ? (int)(4 + 3 * ship + style) : -1; }

// ---- the run ----
static void submit(uint32_t mode, uint32_t ship, uint32_t style, int ending) {
  if (G16(A_PRACTICE) || G16(A_MANAGER + 0x134)) return;
  int i = slot(mode, ship, style), d = difficulty(), b = density(), cont = G32(A_PLAYER + 0x50); if (i < 0) return;
  Rec r = {.score = ((IMPL uint64_t (*)(void *))G(0x204590))((void *)G(A_PLAYER + 0x2c)), .stage = G32(A_MANAGER + 0x5c) + (ending ? 1 : 0),
           .round = G32(A_MANAGER + 0x64), .area = G32(A_MANAGER + 0x6c), .ex = G32(A_MANAGER + 0x184) == 1, .date = (int64_t)time(NULL)};
  load(); char a[40], c[80]; name(a, sizeof a, i); cut(c, sizeof c, &r); Rec *o = &F.r[b][d][i]; int better = !cont && r.score > o->score;
  dslog("records: %s, %s, %s, %s: score %llu, %s, continues %d (record %llu) -> %s", ending ? "ending" : "CONTINUE? answered", g_bn[b], g_dn[d], a, (unsigned long long)r.score, c, cont,
        (unsigned long long)o->score, cont ? "only the first credit counts" : better ? "NEW RECORD" : "kept");
  if (better) { *o = r; g_run = o; store(); }
}
// The score and the cut are those of the first credit; CONTINUE in Local Score says how many continues were used after it (user, 4a).
static void continues_step(void) {
  if (!g_run) return;
  int m = (uint16_t)G16(A_MANAGER + 0x54), c = G32(A_PLAYER + 0x50); if (m != 4 || c < 1 || c > 99) return;
  Rec *o = g_run; if (c <= o->ex >> 8) return;
  o->ex = (o->ex & 1) | c << 8; store(); dslog("records: the run of the record goes on, continues used: %d", c);
}
// Hooks on three calls to _saveload_getLocalScore(mode, ship, style). The first two ask for the record to know whether to save: they get
// the game's own, so save.dat follows the game's rules. The third one is the HI-SCORE of the run that begins.
static uint64_t own(uint32_t m, uint32_t s, uint32_t t) { return ((IMPL uint64_t (*)(uint32_t, uint32_t, uint32_t))G(0x15288))(m, s, t); }
__attribute__((used)) uint64_t rec_continue_c(uint32_t m, uint32_t s, uint32_t t) { submit(m, s, t, 0); return own(m, s, t); }
__attribute__((used)) uint64_t rec_ending_c(uint32_t m, uint32_t s, uint32_t t) { submit(m, s, t, 1); return own(m, s, t); }
__attribute__((used)) uint64_t rec_hiscore_c(uint32_t m, uint32_t s, uint32_t t) {
  int i = slot(m, s, t), d = difficulty(), b = density(); g_run = NULL; if (i < 0) return own(m, s, t);
  load(); char a[40]; name(a, sizeof a, i); dslog("records: a run begins, %s, %s, %s, HI-SCORE %llu", g_bn[b], g_dn[d], a, (unsigned long long)F.r[b][d][i].score);
  return F.r[b][d][i].score;
}

// ---- Local Score ----
static int visible(void) { return (uint16_t)G16(A_MANAGER + 0x54) == 1 && (uint16_t)G16(A_MANAGER + 0x56) == 9 && G32(A_TITLEDISP) == 10; }
void records_buttons(uint32_t pressed) {   // pad.c, once per frame
  if (!g_base || !g_seen || ov_is_open()) return;
  if (pressed & SCE_CTRL_LTRIGGER) g_step = -1; else if (pressed & SCE_CTRL_RTRIGGER) g_step = 1;
  else if ((pressed & SCE_CTRL_TRIANGLE) && !smartphone()) g_swap = 1;
}
// Hibachi has a row only when it is open as a ship. Its record can exist without that (UNLOCK ALL): then the row is shown, only while this
// screen is. Called before unlock_step (pad.c), which keeps the game's own values.
void records_step(void) {
  continues_step();
  if (g_hib && (!visible() || ov_unlock_all())) { G16(A_SYSHIBACHI) = 0; g_hib = 0; }
}
// "ARCADE" or "SMARTPHONE" (the first six places) and the difficulty, in the middle of the 19
static void title(void) {
  static int32_t head[2][6]; static int ok = -1; const uint32_t at[2] = {A_TITLE_IP, A_TITLE_AR};
  static const char rk[] = "RANKING";
  if (ok < 0) {
    ok = 1;
    for (int m = 0; m < 2; m++) { for (int i = 0; i < 7; i++) if (G32(at[m] + 4 * (12 + i)) != 0x1cb1 + rk[i] - 'A') ok = 0; memcpy(head[m], (void *)G(at[m]), sizeof head[m]); }
    if (!ok) dslog("[warning] records: unexpected title of Local Score, it is left as it is");
  }
  if (!ok) return;
  int n = strlen(g_dn[g_view]), x = (NT - 7 - n) / 2;
  for (int m = 0; m < 2; m++) {
    int32_t t[NT] = {0}; memcpy(t + x, head[m], sizeof head[m]);
    for (int i = 0; i < n; i++) t[x + 7 + i] = 0x1cb1 + g_dn[g_view][i] - 'A';
    memcpy((void *)G(at[m]), t, sizeof t);
  }
}
__attribute__((used)) void rec_title_c(uint32_t work) {                    // the menus are drawn at 0xda7e8 (and 0xda600)
  int v = visible();
  if (v) {
    load();
    if (!g_seen) { g_view = difficulty(); g_dview = ov_density() ? 1 : 0; g_step = g_swap = 0; gfx_toast(smartphone() ? "L/R: Difficulty" : "L/R: Difficulty.  Triangle: Density"); }
    if ((g_step || g_swap) && G32(A_ACTIVE) == -1) {
      g_view = (g_view + ND + g_step) % ND; ((IMPL void (*)(void))G(0xed7f8))();     // _SE_SELECT
      if (g_swap) { g_dview ^= 1; gfx_toast(g_dview ? "Density: Arcade" : "Density: iPhone"); }
    }
    g_step = g_swap = 0;
    if (!G16(A_SYSHIBACHI) && !ov_unlock_all()) { int h = 0; for (int d = 0; d < ND; d++) h |= F.r[0][d][3].score != 0; if (h) { G16(A_SYSHIBACHI) = 2; g_hib = 1; } }
    title();
    for (int i = 0; i < NR; i++) {      // 0-3: Smartphone Mode
      const Rec *r = &F.r[i < 4 ? 0 : g_dview][g_view][i]; memcpy((void *)G(A_R_SCORE + 8 * i), &r->score, 8);
      G32(A_R_STAGE + 4 * i) = r->stage; G32(A_R_ROUND + 4 * i) = r->round; G32(A_R_AREA + 4 * i) = r->area; G32(A_R_EX + 4 * i) = r->ex & 1; G32(A_R_CONT + 4 * i) = r->ex >> 8;
    }
  }
  g_seen = v;
  ((IMPL void (*)(uint32_t))G(0xca0d4))(work);
}

// ---- the dot of the title: white IPHONE, red ARCADE ----
// The game has just drawn the bar of the title and is going to copy the list of its letters (_memcpy, one call for each mode): there r6
// is the height of the title, which slides in and out, so the dot goes with it. It is made of strips of the white square that the game
// has in its first sheet (it is there to colour the background of this same screen). Colours as the game keeps them: bytes r, g, b, a.
__attribute__((used)) uintptr_t rec_o_copy;
static void strip(float x, float y, float w, float h, uint32_t rgba, int pri) {      // in pixels of the HD version
  uint32_t r = ((IMPL uint32_t (*)(uint32_t, uint32_t, uint32_t, uint32_t))G(0xa160))(0x1cb1, 0, 0, pri); if (!r) return;   // _CVSpMoveSys
  float *f = (float *)(uintptr_t)r; uint32_t *u = (uint32_t *)(uintptr_t)r;
  f[0] = x; f[1] = y; *(uint16_t *)(uintptr_t)(r + 0x14) = 0; u[6] = 8; u[7] = 456; f[8] = w; f[9] = h; u[13] = rgba;
}
static void disc(float cx, float cy, int rad, uint32_t rgba, int pri) {
  for (int i = -rad; i < rad; i += 2) { float d = (float)(i + 1), w = sqrtf((float)(rad * rad) - d * d); strip(cx - w, cy + (float)i, 2 * w, 2, rgba, pri); }
}
__attribute__((used)) void rec_dot_c(int32_t title_y) {      // the bar is in 0xe6 and the letters in 0xec
  static const uint32_t col[NB][3] = {{0xff685450, 0xffece4e2, 0xffffffff}, {0xff10105a, 0xff1818e6, 0xffb4b4ff}};
  if (!visible() || smartphone()) return;
  float x = 2.0f * (float)G32(0x40ccc0) + 550, y = 2.0f * (float)(title_y + G32(0x40ccc4)) + 23;   // _MENU_OFS_X, _Y
  const uint32_t *c = col[g_dview]; disc(x, y, 17, c[0], 0xe7); disc(x, y, 14, c[1], 0xe8); disc(x - 4, y - 5, 5, c[2], 0xe9);
}

// ---- Operator in Japanese, texts in English ----
// The game has one language for both (_g_langtype, 0 = Japanese). In the 29 places that choose a voice, or load or release one, it is made
// to read a 0. (The touchHLE report also changed the 45 calls to MusicArrangeCheck: they are the game's option of arranged music, they
// have nothing to do with the voices, and here they stay as they are. 0x589ac, also in its list and here in 4a and 4b, is not a voice:
// it chooses the sheet with the texts of the scenes after stage 5, data0040 or data0041, and they were missing.)
static void patch_operator(void) {
  static const uint32_t B[] = {0xc9190, 0xec6ec, 0xedea0, 0xeded8, 0xedf10, 0xedf48, 0xedf80, 0xedfb8, 0xedff0, 0xee028, 0xee060, 0xee0a0, 0xee0d8, 0xee110, 0xee148, 0xee180, 0xee1b8};
  static const uint32_t C[] = {0x57cf8, 0x57de0, 0x57ecc, 0x57fb8, 0x580ac, 0x581b0, 0x58554, 0x5863c, 0x58728, 0x58824, 0x58904, 0x58a58};
  enum { NP = sizeof B / 4, NC = sizeof C / 4 };
  if (!ov_operator()) { dslog("operator: English"); return; }
  for (int i = 0; i < NP + NC; i++) {   // all of them or none: ldr r3, [r3] / ldr r3, [pc, r3]
    uint32_t a = i < NP ? B[i] : C[i - NP], w = i < NP ? 0xe5933000u : 0xe79f3003u;
    if ((uint32_t)G32(a) != w) { dslog("[warning] operator: unexpected code at game+%#x (%08x), it stays in English", (unsigned)a, (unsigned)G32(a)); return; }
  }
  for (int i = 0; i < NP + NC; i++) G32(i < NP ? B[i] : C[i - NP]) = (int32_t)0xe3a03000u;   // mov r3, #0
  dslog("operator: Japanese (%d places)", NP + NC);
}

// ---- installation ----
// The wrapper keeps r0-r3 and gives back r0 and r1 (the 64 bits of a score).
#define THUNK(name, fn) ".global " name "\n .type " name ", %function\n " name ":\n  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n  ldr r12, =" fn "\n  blx r12\n  mov sp, r4\n  pop {r4, pc}\n .ltorg\n"
__asm__(".arm\n .align 2\n" THUNK("rec_th_cont", "rec_continue_c") THUNK("rec_th_end", "rec_ending_c") THUNK("rec_th_hi", "rec_hiscore_c") THUNK("rec_th_title", "rec_title_c")
        ".global rec_th_copy\n .type rec_th_copy, %function\n rec_th_copy:\n  push {r0-r4, lr}\n  mov r0, r6\n  mov r4, sp\n  bic sp, sp, #7\n  ldr r12, =rec_dot_c\n  blx r12\n  mov sp, r4\n  pop {r0-r4, lr}\n"
        "  ldr r12, =rec_o_copy\n  ldr pc, [r12]\n .ltorg\n .thumb\n");
void rec_th_cont(void), rec_th_end(void), rec_th_hi(void), rec_th_title(void), rec_th_copy(void);
void records_patch_code(int (*hook)(uint32_t, uint32_t, void *)) {   // from pad_patch_code: before the caches are flushed
  int a = hook(0x6279c, 0x15288, rec_th_cont), b = hook(0x2a79c, 0x15288, rec_th_end), c = hook(0x6011c, 0x15288, rec_th_hi),
      d = hook(0xda7e8, 0xca0d4, rec_th_title), e = hook(0xda600, 0xca0d4, rec_th_title);
  dslog("records: by density and difficulty (2 x 3 x 13), first credit only: continue %s, ending %s, HI-SCORE %s, Local Score %s", a ? "ready" : "OFF", b ? "ready" : "OFF", c ? "ready" : "OFF", d && e ? "ready" : "OFF");
  rec_o_copy = (uintptr_t)G(0x3a6f2c);                                 // _memcpy
  int f = hook(0xd5d4c, 0x3a6f2c, rec_th_copy), g = hook(0xd5dd0, 0x3a6f2c, rec_th_copy);
  if (!f || !g) dslog("[warning] records: no dot of the density in the title");
  patch_operator();
}
