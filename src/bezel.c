// Bezels: which picture goes beside the game, chosen here; gl.c loads and draws it.
//   Landscape, in play:  the game covers x 276-683. Bezel of the stage (three styles) or of the last bosses, or one fixed by hand.
//   Landscape, in menus: the game covers x 299-660. bezel_menu1.png ... bezel_menu7.png.
//   Portrait (TATE):     bezel_vertical.png, bands of 72 lines at the top and at the bottom.
// The pictures are 960x544 PNG (the vertical one 544x960). They are looked for in ux0:data/daifukkatsu first, then in the VPK
// (app0:bezels/). SELECT + R: next bezel; in play it changes the style to Manual, whose bezel stays for the whole run.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "bezel.h"

static const char *const g_style_id[BZ_STYLES] = {"resurrection", "reignite1", "reignite2", "manual"};
static const char *const g_style_label[BZ_STYLES] = {"Resurrection", "Reignite 1", "Reignite 2", "Manual"};
static const char *const g_suffix[3] = {"", "R", "R2"};
int g_bz_style, g_bz_manual = BZ_STAGE1, g_bz_menu = 1;       // the three lines of options.txt
static uint8_t g_have[BZ_COUNT];
static int g_play = BZ_STAGE1, g_flag, g_flag_stage;          // g_flag: bezel of the boss that has appeared

const char *bz_style_id(int s) { return g_style_id[s >= 0 && s < BZ_STYLES ? s : 0]; }
int bz_id(int k, char *b, int n) {       // name of the picture k, as in options.txt; 0 = there is no such number
  b[0] = 0;
  if (k == BZ_OFF) snprintf(b, n, "off");
  else if (k >= BZ_STAGE1 && k < BZ_TAISA) snprintf(b, n, "stage%d%s", (k - BZ_STAGE1) % 5 + 1, g_suffix[(k - BZ_STAGE1) / 5]);
  else if (k == BZ_TAISA) snprintf(b, n, "taisabachi");
  else if (k == BZ_HIBA) snprintf(b, n, "hibachi");
  else if (k >= BZ_USER1 && k < BZ_MENU1) snprintf(b, n, "bezel%d", k - BZ_USER1 + 1);
  else if (k >= BZ_MENU1 && k < BZ_VERT) snprintf(b, n, "menu%d", k - BZ_MENU1 + 1);
  else if (k == BZ_VERT) snprintf(b, n, "vertical");
  else return 0;
  return 1;
}
int bz_file(int k, char *b, int n) {     // file name of the picture k
  char id[24]; if (k <= BZ_OFF || !bz_id(k, id, sizeof id)) return 0;
  snprintf(b, n, k >= BZ_USER1 && k < BZ_MENU1 ? "%s.png" : "bezel_%s.png", id); return 1;
}
static void label(int k, char *b, int n) {
  if (k == BZ_OFF) snprintf(b, n, "Bezel OFF");
  else if (k < BZ_TAISA) snprintf(b, n, "%s - Stage %d", g_style_label[(k - BZ_STAGE1) / 5], (k - BZ_STAGE1) % 5 + 1);
  else if (k == BZ_TAISA) snprintf(b, n, "Taisabachi");
  else if (k == BZ_HIBA) snprintf(b, n, "Hibachi");
  else if (k < BZ_MENU1) snprintf(b, n, "Bezel %d", k - BZ_USER1 + 1);
  else snprintf(b, n, "Menu bezel %d", k - BZ_MENU1 + 1);
}
void bz_set_have(int k, int have) { if (k > 0 && k < BZ_COUNT) g_have[k] = have != 0; }
int bz_have(int k) { return k == BZ_OFF || (k > 0 && k < BZ_COUNT && g_have[k]); }

int bz_option(const char *key, const char *v) {      // a line of options.txt; 1 = it was one of these
  if (!strcmp(key, "bezel_style")) { for (int i = 0; i < BZ_STYLES; i++) if (!strcmp(v, g_style_id[i])) g_bz_style = i; return 1; }
  if (!strcmp(key, "bezel_manual")) { char id[24]; for (int k = 0; k < BZ_MENU1; k++) if (bz_id(k, id, sizeof id) && !strcmp(v, id)) g_bz_manual = k; return 1; }
  if (!strcmp(key, "bezel_menu")) { int k = atoi(v); if (k >= 1 && k <= BZ_MENUS) g_bz_menu = k; return 1; }
  return 0;
}
int bz_options_write(char *b, int n) {
  char id[24]; bz_id(g_bz_manual, id, sizeof id);
  return snprintf(b, n, "bezel_style=%s\nbezel_manual=%s\nbezel_menu=%d\n", bz_style_id(g_bz_style), id, g_bz_menu);
}

// The bosses of the end: pad.c tells when they appear.
void bz_boss(int k, int stage) { g_flag = k; g_flag_stage = stage; }
// m: state of GameManager (2 the ship is chosen, 3 the run is prepared, 4 play, 5 game over, 7 ending); stage: 0-4, then the extra boss.
void bz_state(int m, int stage) {
  if (m < 3) g_flag = 0;
  if (m < 2 || m > 4) return;                       // the last bezel of the run stays in the ending and in Game Over
  if (g_flag && stage != g_flag_stage) g_flag = 0;
  if (g_bz_style == BZ_MANUAL) return;
  // Taisabachi's comes when the fight begins (user, 27-12), not with the General's scene before it: that one keeps the one of Stage 5
  int k = g_flag ? g_flag : BZ_STAGE1 + 5 * g_bz_style + (stage < 0 ? 0 : stage > 4 ? 4 : stage);
  if (bz_have(k)) g_play = k;                         // a picture that is missing: the one before stays
}
int bz_play(void) { return g_bz_style == BZ_MANUAL && bz_have(g_bz_manual) ? g_bz_manual : g_play; }
int bz_menu(void) { return BZ_MENU1 + g_bz_menu - 1; }

void bz_next(int in_play, char *text, int n) {        // SELECT + R; text: notice for the screen
  if (!in_play) {
    int k = g_bz_menu; do k = k % BZ_MENUS + 1; while (k != g_bz_menu && !bz_have(BZ_MENU1 + k - 1));
    g_bz_menu = k; label(bz_menu(), text, n); return;
  }
  int k0 = bz_play(), k = k0; do k = (k + 1) % BZ_MENU1; while (k != k0 && !bz_have(k));
  int was = g_bz_style; g_bz_style = BZ_MANUAL; g_bz_manual = k;
  char l[40]; label(k, l, sizeof l); snprintf(text, n, was == BZ_MANUAL ? "%s" : "Manual: %s", l);
}

// Only what is seen is kept: 300 columns of each side, or the two bands of 72 lines of the vertical one. Transparent parts are black.
void bz_size(int k, int *w, int *h) { if (k == BZ_VERT) { *w = 544; *h = 2 * BZ_BAND; } else { *w = 2 * BZ_SIDE; *h = 544; } }
uint8_t *bz_pack(int k, const uint8_t *px, int w, int h) {
  int W, H, FW = k == BZ_VERT ? 544 : 960, FH = k == BZ_VERT ? 960 : 544; bz_size(k, &W, &H);
  uint8_t *o = malloc(W * H * 4); if (!o || w < 1 || h < 1) { free(o); return NULL; }
  for (int y = 0; y < H; y++) {
    int fy = k == BZ_VERT && y >= BZ_BAND ? y + FH - H : y, sy = h == FH ? fy : (int)((int64_t)fy * h / FH);
    for (int x = 0; x < W; x++) {
      int fx = k != BZ_VERT && x >= BZ_SIDE ? x + FW - W : x, sx = w == FW ? fx : (int)((int64_t)fx * w / FW);
      const uint8_t *s = px + ((size_t)sy * w + sx) * 4; uint8_t *d = o + ((size_t)y * W + x) * 4; unsigned a = s[3];
      for (int c = 0; c < 3; c++) d[c] = a == 255 ? s[c] : (s[c] * a + 127) / 255;
      d[3] = 255;
    }
  }
  return o;
}
