#pragma once
// WAIT CONTROL: the arithmetic, apart from the console so that it can be compared on a PC with the arcade version 1.5 (the function
// 0x100ab920 of dat12.bin, in the PC release).
#include <stdint.h>
#include "waitarc.h"
typedef struct {
  int stage, loop, hidden;             // 0-4 (5: the last bosses); 0-1; hidden route
  int pos;                             // steps since the stage began
  int boss;                            // 1: the fight against the boss of the stage (or Hibachi), 2: against Taisabachi
  int attack;                          // the last one that began, with the numbers of the arcade
} WcPlace;
// Part of the game (row of wc_cost), and milliseconds that it adds by itself.
// (The arcade also has two amounts for the scenery of Stage 1 in the second loop, of 0.08 and 0.05 ms at most; the first is left out.)
static inline int wc_part(const WcPlace *p, float *add) {
  int s = p->stage, n = p->pos; float a = 0; int r;
#define IN(from, to) (n >= (from) && n <= (to))
  if (!p->loop) switch (s) {
    case 0: r = 0; break;
    case 1: r = 1; if (n <= 700) a = -3.9f; else if (p->hidden ? IN(5780, 5840) : IN(6860, 6920)) a = 5.5f; else if (p->hidden && IN(1815, 1940)) a = 2.0f; break;
    case 2: r = 2; if (IN(2550, 2850)) a = 3.6f; break;
    case 3: r = 3; break;
    default: r = n >= (p->hidden ? 12100 : 12500) ? 5 : 4; if (IN(800, 2850)) a = 2.9f; break;
  } else switch (s) {
    case 0: r = 6; if (p->hidden && p->boss) a = 0.048f; break;
    case 1: r = 7; if (n <= 300) a = 1.5f; break;
    case 2: r = p->boss ? 9 : 8; break;
    case 3: r = p->boss ? 11 : 10; if (IN(980, 1280)) a = 4.0f; break;
    case 4: r = p->boss ? 14 : n >= (p->hidden ? 12100 : 12500) ? 13 : 12; if (IN(800, 2850)) a = 1.0f; if (p->hidden && IN(2850, 3225)) a += 3.5f; if (p->boss && p->attack == 0x17) a -= 5.5f; break;
    default: r = p->boss == 1 ? 16 : 15; if (p->boss == 2 && p->attack == 0x1e) a = 3.0f; break;
  }
#undef IN
  *add = a; return r;
}
// Milliseconds that the picture chip adds by itself, in some places.
static inline float wc_gpu_add(const WcPlace *p, int part) {
  float a = 0;
  if (part == 1) { if (p->hidden ? p->pos >= 6330 && p->pos <= 6390 : p->pos >= 7515 && p->pos <= 7575) a = 7; if (p->attack == 6) a += 4.6f; }
  else if (part == 6) { if (p->hidden && p->boss == 1) a = 2.24f; }
  else if (part == 9) a = p->attack == 8 ? 3 : p->attack == 13 ? 1.5f : 0;
  else if (part == 14) { if (p->attack == 0x12) a = 2; }
  return a;
}
// Cells of 32x32 that a picture touches, as the arcade counts them (0x101a3be0, with its exchange of width and height).
static inline int wc_cells(int u, int v, int w, int h) {
  int y = 256 - v - h, a = 0, b = 0, ye = y, ue = u;
  if (y % 32) { a = 1; ye = (y / 32 + 1) * 32; }
  if (u % 32) { b = 1; ue = (u / 32 + 1) * 32; }
  int c = y - ye + w, d = u - ue + h;
  return (a + c / 32 + !!(c % 32)) * (b + d / 32 + !!(d % 32));
}
// Time of the step in milliseconds: the longer of the processor's (what the game did) and the picture chip's (3.2 us for each cell of
// 32x32 that is touched: a bullet of 8x8 can touch four, so that thousands of small pictures weigh more here than there).
static inline float wc_ms(const WcPlace *p, const uint32_t *n, uint32_t cells, float *gpu) {
  float t; int part = wc_part(p, &t); const float *c = wc_cost[part];
  for (int i = 0; i < WC_KINDS; i++) t += (float)n[i] * c[i] * 0.001f;
  float g = wc_gpu_add(p, part) + (float)cells * (part == 11 ? 0.0024f : 0.0032f);
  *gpu = g; if (g > t) t = g;
  return t > 0 ? t : 0;
}
// Refreshes that the step is held beyond its own: 1 over 16.67 ms, 2 over 50, 3 over 83.3... In Stage 3 of the second loop (not its boss)
// and against Hibachi each further one comes sooner: 40, 63.3... soft: the slow motion that the game asks for (g_wait = 2,
// SoftSyncWait), which counts when the time asks for nothing.
static inline uint32_t wc_extra(float ms, int part, int soft) {
  return ms >= 16.6666f ? 1 + (uint32_t)((ms - 16.6666f) / (part == 8 || part == 16 ? 23.3332f : 33.3332f)) : soft ? 1 : 0;
}
