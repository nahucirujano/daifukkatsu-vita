// The next stage read before it is needed (build 4d).
// Measured in the log of 4c: between two stages the game reads 8 to 11 sheets and 5 to 14 MB of sound on the main thread, and the
// music of the stage some seconds later (10 MB more): 2.8 s of still picture in SD, 3 to 4.2 s in HD, and 1.1-1.3 s for the music.
// [bandwidth-bound: memory card, ~9.5 MB/s]. What each stage reads is always the same, so a thread on core 2 reads it little by
// little during the stage before, and it waits in memory (up to 61 MiB in HD; the heap has 192 and the game uses 60 at most).
#ifndef AHEAD_HOST
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/fcntl.h>
#include "ds.h"
#endif
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "texcache.h"
#include "ahead.h"

#define CHUNK (128 * 1024)
#define MAXE  32
enum { NONE, QUEUED, READING, READY };
typedef struct { int16_t num; uint8_t kind; volatile uint8_t state, drop; uint8_t stage; uint8_t *b; uint32_t n; } Ent;
static Ent g_e[MAXE]; static SceKernelLwMutexWork g_mx; static int g_init; static SceUID g_th = -1;
static volatile int g_hold, g_rush, g_cur = -1, g_mus;   // g_mus: 1 = the next stage is being loaded, 2 = its music was asked for
static uint64_t g_t0; static uint32_t g_read_kb, g_hits, g_miss; static volatile int g_said = 1;
static void lock(void) { sceKernelLockLwMutex(&g_mx, 1, NULL); }
static void unlock(void) { sceKernelUnlockLwMutex(&g_mx, 1); }

// sheets of each stage (mapType of LoadStageImage), in the order of the game, and sounds read with them
static const int16_t SHEETS[6][12] = {{0}, {58, 5, 6, 7, 300, 23, 24, 25}, {58, 8, 9, 10, 296, 301, 26, 27}, {58, 11, 12, 13, 14, 15, 16, 302, 28, 29},
  {58, 17, 18, 19, 20, 297, 303, 30, 31, 53, 54}, {58, 297, 298, 38, 39, 308, 309, 41}};
static const int16_t SOUNDS[6][5] = {{0}, {64, 65}, {70, 71}, {64, 65}, {0}, {86, 87, 90, 91}};
static const int16_t MUSIC[2][6][5] = {{{0}, {73}, {76, 77}, {80, 81}, {85, 70, 71}, {0}}, {{0}, {75}, {78, 79}, {82, 83}, {85, 70, 71}, {0}}};   // by route

static void path_of(const Ent *e, char *p, int n) {
  if (e->kind == AHEAD_FILE) snprintf(p, n, GAME_DIR "/app/data%04d.bin", e->num);
  else tc_sheet_path(e->num, e->kind == AHEAD_SD, p, n);
}
static uint8_t *read_slowly(const char *p, const Ent *e, uint32_t *n) {
  SceUID fd = sceIoOpen(p, SCE_O_RDONLY, 0); if (fd < 0) return NULL;
  int len = (int)sceIoLseek(fd, 0, SCE_SEEK_END), at = 0; sceIoLseek(fd, 0, SCE_SEEK_SET);
  uint8_t *b = len > 0 ? malloc(len) : NULL;
  if (!b) { static int k; if (k++ < 5) dslog("[RAM-bound] [warning] stage ahead: no memory for %s (%d bytes), it will be read when needed", p, len); }
  while (b && at < len) {
    if (e->drop) { free(b); b = NULL; break; }
    int k = len - at < CHUNK ? len - at : CHUNK; if (sceIoRead(fd, b + at, k) != k) { free(b); b = NULL; break; }
    at += k; if (!g_rush) sceKernelDelayThread(10000);     // the game's own reads and the sound go in between
    while (g_hold > 0 && !g_rush) sceKernelDelayThread(2000);
  }
  sceIoClose(fd); *n = (uint32_t)len; return b;
}
static int thread(SceSize sz, void *a) {
  for (;;) {
    int k = -1; char p[256];
    if (g_hold <= 0) { lock(); for (int i = 0; i < MAXE; i++) if (g_e[i].state == QUEUED) { k = i; g_e[i].state = READING; path_of(&g_e[i], p, sizeof p); break; } unlock(); }
    if (k < 0) {
      if (!g_said) { g_said = 1; dslog("[OK] stage ahead: %u KiB in memory, read in %.1f s in the background", (unsigned)g_read_kb, (sceKernelGetProcessTimeWide() - g_t0) / 1e6); }
      sceKernelDelayThread(50000); continue;
    }
    Ent *e = &g_e[k]; uint32_t n = 0; uint8_t *b = read_slowly(p, e, &n);
    lock();
    if (b && !e->drop) { e->b = b; e->n = n; e->state = READY; g_read_kb += n >> 10; b = NULL; } else { e->state = NONE; e->drop = 0; e->num = 0; }
    unlock(); free(b);
  }
  return 0;
}
static void drop_(Ent *e) {   // under the lock
  if (e->state == READING) { e->drop = 1; return; }
  free(e->b); memset(e, 0, sizeof *e);
}
static void want(int num, int kind, int stage) {   // under the lock
  int f = -1; for (int i = 0; i < MAXE; i++) { if (g_e[i].state && !g_e[i].drop && g_e[i].num == num && g_e[i].kind == kind) { g_e[i].stage = (uint8_t)stage; return; } if (!g_e[i].state && f < 0) f = i; }
  if (f < 0) return;
  g_e[f] = (Ent){.num = (int16_t)num, .kind = (uint8_t)kind, .state = QUEUED, .stage = (uint8_t)stage};
  if (g_said) { g_said = 0; g_t0 = sceKernelGetProcessTimeWide(); g_read_kb = 0; }
}
uint8_t *ahead_take(int num, int kind, uint32_t *n) {   // the file in memory (the caller frees it), or NULL
  if (!g_init || num < 0) return NULL;
  uint8_t *b = NULL; lock();
  for (int i = 0; i < MAXE; i++) { Ent *e = &g_e[i]; if (!e->state || e->drop || e->num != num || e->kind != kind) continue;
    if (e->state == READING) { g_rush = 1; while (e->state == READING) { unlock(); sceKernelDelayThread(500); lock(); } g_rush = 0; }
    if (e->state == READY && e->b) { b = e->b; *n = e->n; g_hits++; if (e->kind != AHEAD_FILE && e->stage == g_cur + 1 && !g_mus) g_mus = 1; } else g_miss++;
    memset(e, 0, sizeof *e); break; }
  unlock(); return b;
}
void ahead_hold(int d) { __atomic_add_fetch(&g_hold, d, __ATOMIC_SEQ_CST); }   // the game itself is reading: the thread waits
static void report(const char *when) {
  if (g_hits || g_miss) dslog("%s stage ahead (%s): %u files were in memory, %u were not ready", g_miss ? "[bandwidth-bound: memory card]" : "[OK]", when, (unsigned)g_hits, (unsigned)g_miss);
  g_hits = g_miss = 0;
}
static void want_music(int stage, int route) {
  lock(); for (int k = 0; k < 5 && MUSIC[route == 1][stage][k]; k++) want(MUSIC[route == 1][stage][k], AHEAD_FILE, stage); unlock();
}
// once per frame, main thread. state: of GameManager (4 = play); stage 0-5; route and next route: 1 = hidden
// The music of a stage (build 5a): asked for when the pictures of the stage are taken, during the results. The number of the stage only
// changes when the game itself asks for the music, and in 4d both reads were at the same time: 1.4 s of still picture.
void ahead_tick(int state, int stage, int route, int next_route, int practice, int arranged, int sd) {
  static int t, away, was_sd;
  if (state != 4 || practice || stage < 0 || stage > 5) {
    if (g_cur >= 0 && (++away > 120 || practice)) { report("end of the run"); lock(); for (int i = 0; i < MAXE; i++) if (g_e[i].state) drop_(&g_e[i]); unlock(); g_cur = -1; g_mus = 0; }
    return;
  }
  away = 0;
  if (!g_init) { sceKernelCreateLwMutex(&g_mx, "dfk_ahead", 0, 0, NULL); g_init = 1; }
  if (g_th < 0) { g_th = sceKernelCreateThread("dfk_ahead", thread, 0x10000100 + 0x10, 0x4000, 0, 0x40000 /* core 2 */, NULL);
    if (g_th < 0 || sceKernelStartThread(g_th, 0, NULL) < 0) { static int k; if (!k++) dslog("[warning] stage ahead: no thread (%08x)", g_th); g_th = -1; return; } }
  if (g_mus == 1 && g_cur >= 0 && g_cur < 5) { g_mus = 2; if (!arranged) want_music(g_cur + 1, next_route); }
  if (stage != g_cur) {    // a stage begins
    int first = g_cur < 0, asked = g_mus == 2; g_cur = stage; g_mus = 0; t = 0; was_sd = sd;
    if (!first && !arranged && !asked) want_music(stage, route);    // its pictures were not read ahead
  }
  t++;
  if ((t == 1500 || (t > 1500 && sd != was_sd)) && stage < 5) {   // 25 s of play: what the next stage will read
    was_sd = sd; report("last change of stage"); lock();
    for (int i = 0; i < MAXE; i++) { Ent *e = &g_e[i]; if (!e->state) continue;
      if (e->stage < stage || (e->stage == stage && e->kind != AHEAD_FILE) || (e->kind != AHEAD_FILE && (e->kind == AHEAD_SD) != (sd && tc_sd_has(e->num)))) drop_(e); }
    const int16_t *s = SHEETS[stage + 1]; for (int k = 0; k < 12 && s[k]; k++) want(s[k], sd && tc_sd_has(s[k]) ? AHEAD_SD : AHEAD_HD, stage + 1);
    if (!arranged) { s = SOUNDS[stage + 1]; for (int k = 0; k < 5 && s[k]; k++) want(s[k], AHEAD_FILE, stage + 1); }
    unlock();
  }
}
