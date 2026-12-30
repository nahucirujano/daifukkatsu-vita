// MUSIC (Options menu, build 5a): the "Arcade" music of the game played from the files of the PC versions, which the user copies to
// ux0:data/daifukkatsu/music from an own copy. "Arcade" and "Smartphone" are the two values of the game's own Sound option, kept by
// the game for each mode: only the first one is replaced, the other goes on as always.
//   ARCADE HQ     m*.bin    the same recordings at 44.1 kHz (the iPhone has them at 22 kHz)
//   BLACK LABEL   mb*.bin   BL ARRANGE  mk*.bin
//   REIGNITE      ms*.bin   nine tunes; the rest is the Arcade one, as in that game's own list
// In REIGNITE, the second half of Stage 5 (after its last mid-boss, where the game begins the tune of the stage again) has the first
// two of its Stage 6: m14.bin once, with a fade at its end as in that game, and then m14_2.bin. Without them, the tune of the stage.
// A tune without file is the game's. The files are a header of 0x138 bytes and a WAV of 16 bits, stereo, 44.1 kHz, with its loop.
// The game goes on playing its own sound, and everything it does (pause, fade, volume, change of tune) is followed: the mixer
// (audio.c) lets it advance without being heard, and calls here instead. The file is read little by little by a thread on core 2;
// the beginning of every tune of the set is kept in memory, so it starts at once.
#ifndef MUSIC_HOST
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/threadmgr.h>
#include "ds.h"
#endif
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "music.h"

#define TUNES 18
#define T_STAGE5 12
#define T_HALF   16                 // second half of Stage 5: this one and then the next
#define FADE     110250             // frames: 2.5 s
#define HEAD  16384                 // frames of each tune kept in memory (0.37 s)
#define RING  (1u << 18)            // frames read ahead: 1 MiB, 5.9 s
#define CHUNK 8192                  // frames of each read
static const char *const g_num[TUNES] = {"01", "02", "03", "04", "05", "06", "07a", "07b", "08a", "08b", "09a", "09b", "10", "11", "12", "13", "14", "14_2"};
static const char *const g_pre[MUS_SETS] = {"", "m", "mb", "mk", "ms"};
// Volume of each set, so that all of them sound as loud as the game's (measured in the files: +2.7, +1.6 and +2 dB)
static const int g_trim[MUS_SETS] = {256, 256, 188, 213, 203};
static const char *const g_name[TUNES] = {"select", "stage 1", "boss 1", "stage clear", "name entry", "boss 2", "stage 2", "stage 2 hidden", "stage 3", "stage 3 hidden", "stage 4", "stage 4 hidden", "stage 5", "last boss", "Hibachi", "ending", "stage 5 second half", "stage 5 second half"};

// ---- the sounds of the game ----
#define A_ELSOUND  0x3e8454         // -> pointer to the evac_sound object
#define A_IVAR_SRC 0x3b52cc         // offset of its table of OpenAL sources, by number of sound
// Sounds 0 to 33: the tunes of g_SelectBGM, g_Stage1BGM, ... in pairs (first part, loop); 16 and 25 are not music
static int tune_of(int id) { if (id < 0 || id > 33 || id == 16 || id == 25) return -1; return (id - (id > 16) - (id > 25)) / 2; }
int mus_source(uint32_t name, int *intro) {
  if (!name || !g_base) return -1;
  uint32_t pp = (uint32_t)G32(A_ELSOUND), o = pp ? *(volatile uint32_t *)(uintptr_t)pp : 0; if (!o) return -1;
  const volatile uint32_t *t = *(const volatile uint32_t *volatile *)(uintptr_t)(o + (uint32_t)G32(A_IVAR_SRC)); if (!t) return -1;
  for (int id = 0; id < 34; id++) if (t[id] == name) { int k = tune_of(id); if (k < 0) return -1; *intro = !((id - (id > 16) - (id > 25)) & 1); return k; }
  return -1;
}

// The four places where the fight against the last mid-boss of Stage 5 ends and the game asks for the music of the stage again
volatile int g_mus_half; uintptr_t g_mus_stage5; static int g_second;
#ifndef MUSIC_HOST
__asm__(".arm\n .align 2\n .global mus_th_half\n .type mus_th_half, %function\n mus_th_half:\n  ldr r12, =g_mus_half\n  mov r3, #1\n  str r3, [r12]\n"
        "  ldr r12, =g_mus_stage5\n  ldr r12, [r12]\n  bx r12\n .ltorg\n .thumb\n");
void mus_th_half(void);
void music_patch_code(int (*hook_bl)(uint32_t, uint32_t, void *)) {   // pad.c, before the caches are flushed
  static const uint32_t at[4] = {0x1b1d98, 0x1b2a2c, 0x1bb8b8, 0x1bc5c8}; int n = 0; g_mus_stage5 = G(0xeeb8c);
  for (int i = 0; i < 4; i++) n += hook_bl(at[i], 0xeeb8c, mus_th_half);
  if (n != 4) dslog("[warning] music: second half of Stage 5, %d of 4 places found", n);
}
#endif
int mus_started(int k, int intro) {   // main thread: the game begins to play this tune. Returns the one that it stands for
  if (intro) { g_second = k == T_STAGE5 && g_mus_half; g_mus_half = 0; }
  return k == T_STAGE5 && g_second ? T_HALF : k;
}

// ---- files ----
typedef struct { volatile int ok; int from; uint32_t off, frames, l0, l1; int16_t *head; uint32_t nhead; } Tune;   // from: set of the file; l0-l1: loop
static Tune g_t[TUNES];
static volatile int g_want, g_loaded; static volatile uint32_t g_epoch; static int g_have[MUS_SETS] = {1, -1, -1, -1, -1};
// Reignite has a single tune for the bosses (ms03): it is heard in the two that the game has
static const char *num_of(int set, int k) { return g_num[set == MUS_REIGNITE && k == 5 ? 2 : k]; }
static void path_of(int set, int k, char *p, int n) { snprintf(p, n, GAME_DIR "/music/%s%s.bin", g_pre[set], num_of(set, k)); }
int mus_have(int s) {               // known by its Stage 1
  if (s < 0 || s >= MUS_SETS) return 0;
  if (g_have[s] < 0) { char p[96]; path_of(s, 1, p, sizeof p); SceIoStat st; g_have[s] = sceIoGetstat(p, &st) >= 0; }
  return g_have[s];
}
static int rd(SceUID fd, uint32_t at, void *b, int n) { if (sceIoLseek(fd, at, SCE_SEEK_SET) < 0) return -1; return sceIoRead(fd, b, n); }
static int open_tune(int set, int k, Tune *t, int16_t *head) {   // 1 = good
  char p[96]; path_of(set, k, p, sizeof p); SceUID fd = sceIoOpen(p, SCE_O_RDONLY, 0); if (fd < 0) return 0;
  uint32_t len = (uint32_t)sceIoLseek(fd, 0, SCE_SEEK_END), q = 0x138 + 12, h[11]; uint16_t f[8] = {0}; int good = 0;
  t->off = t->frames = t->l0 = t->l1 = 0;
  if (rd(fd, 0x138, h, 12) == 12 && h[0] == 0x46464952u && h[2] == 0x45564157u) for (int i = 0; i < 16 && q + 8 <= len; i++) {
    if (rd(fd, q, h, 8) != 8) break;
    if (h[0] == 0x20746d66u && h[1] >= 16) { if (rd(fd, q + 8, f, 16) != 16) break; }
    else if (h[0] == 0x61746164u) { t->off = q + 8; t->frames = (h[1] < len - t->off ? h[1] : len - t->off) / 4; }
    else if (h[0] == 0x6c706d73u && h[1] >= 60) { uint32_t s[15]; if (rd(fd, q + 8, s, 60) == 60 && s[7]) { t->l0 = s[11]; t->l1 = s[12] + 1; } }
    if (h[1] > len) break;
    q += 8 + h[1] + (h[1] & 1);
  }
  if (f[0] == 1 && f[1] == 2 && f[2] == 44100 && f[7] == 16 && t->frames > HEAD) {
    if (t->l1 > t->frames || t->l1 <= t->l0) { t->l1 = t->frames; if (t->l0 >= t->l1) t->l0 = 0; }
    good = t->l1 - t->l0 > CHUNK && t->l1 > HEAD && rd(fd, t->off, head, HEAD * 4) == HEAD * 4;
  }
  sceIoClose(fd); if (!good) dslog("[warning] music: %s is not one of the expected files, the game's own is used", p);
  t->from = set; t->nhead = HEAD; return good;
}
static int16_t *g_heads;
static void load_set(int set) {
  for (int k = 0; k < TUNES; k++) g_t[k].ok = 0;
  sceKernelDelayThread(30000);                    // (the mixer finishes the block it was at)
  int n = 0, own = 0, half = 0;
  if (set && !g_heads) g_heads = malloc(TUNES * HEAD * 4);
  if (set && !g_heads) dslog("[RAM-bound] [error] music: no memory for the beginnings of the tunes [memory exhaustion]");
  else if (set) for (int k = 0; k < TUNES && g_want == set; k++) {
    Tune *t = &g_t[k]; t->head = g_heads + k * HEAD * 2;
    if (k >= T_HALF) { if (set == MUS_REIGNITE && open_tune(MUS_ARCADE, k, t, t->head)) { __atomic_store_n(&t->ok, 1, __ATOMIC_RELEASE); half++; } continue; }
    int s = open_tune(set, k, t, t->head) ? set : set == MUS_REIGNITE && open_tune(MUS_ARCADE, k, t, t->head) ? MUS_ARCADE : 0;
    if (s) { __atomic_store_n(&t->ok, 1, __ATOMIC_RELEASE); n++; own += s == set; }
  }
  g_epoch++; g_loaded = set;
  if (set && g_want == set) dslog("%s music: %s, %d of %d tunes found (%d of them its own)%s", n == T_HALF ? "[OK]" : "[warning]", (const char *[]){"", "ARCADE HQ", "BLACK LABEL", "BL ARRANGE", "REIGNITE"}[set], n, T_HALF, own, set != MUS_REIGNITE ? "" : half == 2 ? ", with the second half of Stage 5" : ", without the second half of Stage 5");
}

// ---- reading ahead ----
static int16_t *g_ring; static volatile uint32_t g_w, g_r;        // frames; the thread writes, the mixer reads
static volatile uint32_t g_req, g_ack; static volatile int g_rset, g_rtune;     // track asked for by the mixer, and the one in the ring
static uint32_t g_under;
static int mus_thread(SceSize sz, void *a) {
  SceUID fd = -1; uint32_t at = 0; Tune t; memset(&t, 0, sizeof t); int k = 0, bad = 0;
  g_ring = malloc(RING * 4); if (!g_ring) { dslog("[RAM-bound] [error] music: no memory to read ahead [memory exhaustion]"); return 0; }
  for (;;) {
    if (g_want != g_loaded) { if (fd >= 0) sceIoClose(fd); fd = -1; load_set(g_want); }
    uint32_t q = __atomic_load_n(&g_req, __ATOMIC_ACQUIRE);
    if (q != g_ack) {
      if (fd >= 0) sceIoClose(fd);
      k = g_rtune; t = g_t[k]; fd = -1; bad = 0; char p[96];
      if (t.ok) { path_of(t.from, k, p, sizeof p); fd = sceIoOpen(p, SCE_O_RDONLY, 0); }
      at = t.nhead; g_w = g_r = 0; __atomic_store_n(&g_ack, q, __ATOMIC_RELEASE);
      if (fd >= 0) dslog("music: %s (%s%s.bin)", g_name[k], g_pre[t.from], num_of(t.from, k));
    }
    if (fd < 0 || RING - (g_w - g_r) < CHUNK) { sceKernelDelayThread(fd < 0 ? 5000 : 40000); continue; }
    if (at >= t.l1 && k == T_HALF) {      // the second of the two, from its beginning
      sceIoClose(fd); k++; t = g_t[k]; at = 0; char p[96]; path_of(t.from, k, p, sizeof p); fd = sceIoOpen(p, SCE_O_RDONLY, 0); if (fd < 0) continue;
      dslog("music: %s (%s%s.bin)", g_name[k], g_pre[t.from], num_of(t.from, k));
    }
    if (at >= t.l1) at = t.l0;
    uint32_t w = g_w, n = t.l1 - at < CHUNK ? t.l1 - at : CHUNK, room = RING - (w & (RING - 1)); if (n > room) n = room;
    int got = rd(fd, t.off + at * 4, g_ring + (w & (RING - 1)) * 2, n * 4);
    if (got != (int)n * 4) {        // after the console slept the file has to be opened again
      if (bad++ < 5) dslog("[bandwidth-bound: memory card] [warning] music: read failed (%08x), opened again", (unsigned)got);
      sceIoClose(fd); char p[96]; path_of(t.from, k, p, sizeof p); sceKernelDelayThread(200000); fd = sceIoOpen(p, SCE_O_RDONLY, 0); if (fd < 0) sceKernelDelayThread(500000), fd = sceIoOpen(p, SCE_O_RDONLY, 0);
      continue;
    }
    if (k == T_HALF && at + n + FADE > t.l1) { int16_t *s = g_ring + (w & (RING - 1)) * 2;
      for (uint32_t i = 0; i < n; i++) if (at + i + FADE > t.l1) { float g = cosf((at + i + FADE - t.l1) * (1.5707963f / FADE)); s[i * 2] = (int16_t)(s[i * 2] * g); s[i * 2 + 1] = (int16_t)(s[i * 2 + 1] * g); } }
    at += n; __atomic_store_n(&g_w, w + n, __ATOMIC_RELEASE);
    if (g_w - g_r > RING / 4) sceKernelDelayThread(4000);         // the game's own reads go in between
  }
  return 0;
}
void mus_poll(int set) {
  static int started;
  if (set != g_want) g_want = set;
  if (set && !started) { started = 1; SceUID t = sceKernelCreateThread("dfk_music", mus_thread, 0x10000100 + 8, 0x4000, 0, 0x40000 /* core 2 */, NULL);
    if (t < 0 || sceKernelStartThread(t, 0, NULL) < 0) dslog("[warning] music: no thread (%08x), the game's own is used", (unsigned)t); }
}
static int resolve(int k) { return k == T_HALF && !(__atomic_load_n(&g_t[T_HALF].ok, __ATOMIC_ACQUIRE) && __atomic_load_n(&g_t[T_HALF + 1].ok, __ATOMIC_ACQUIRE)) ? T_STAGE5 : k; }
int mus_ready(int set, int k) { k = resolve(k); return set > 0 && set == g_loaded && set == g_want && g_ring && k >= 0 && k < TUNES && __atomic_load_n(&g_t[k].ok, __ATOMIC_ACQUIRE); }

// ---- mixer ----
static uint32_t g_cepoch; static int g_cset, g_ctune = -1, g_gain, g_tail; static uint32_t g_pos, g_frac; static int32_t g_a[2], g_b[2];   // pos: frames taken from the track
static int next_frame(int32_t *o) {                    // 0 = not read yet
  const Tune *t = &g_t[g_ctune];
  if (g_pos < t->nhead) { const int16_t *s = t->head + g_pos * 2; o[0] = s[0]; o[1] = s[1]; g_pos++; return 1; }
  uint32_t r = g_r; if (__atomic_load_n(&g_ack, __ATOMIC_ACQUIRE) != g_req || r == __atomic_load_n(&g_w, __ATOMIC_ACQUIRE)) return 0;
  const int16_t *s = g_ring + (r & (RING - 1)) * 2; o[0] = s[0]; o[1] = s[1]; g_pos++; __atomic_store_n(&g_r, r + 1, __ATOMIC_RELEASE); return 1;
}
static void mix(int32_t *acc, int n, int gain) {
  const uint32_t step = (uint32_t)((44100ull << 16) / 48000);      // 16.16
  int g = gain * g_trim[g_cset ? g_t[g_ctune].from : 0] >> 8, wait = 0;
  for (int i = 0; i < n; i++) {
    while (g_frac >= 65536) { int32_t x[2]; if (!next_frame(x)) { wait = 1; break; } g_a[0] = g_b[0]; g_a[1] = g_b[1]; g_b[0] = x[0]; g_b[1] = x[1]; g_frac -= 65536; }
    if (wait) break;                                   // silence for the rest of the block, and it goes on from the same place
    int32_t f = g_frac >> 2;                           // 14 bits
    acc[i * 2] += ((g_a[0] + ((g_b[0] - g_a[0]) * f >> 14)) * g) >> 8; acc[i * 2 + 1] += ((g_a[1] + ((g_b[1] - g_a[1]) * f >> 14)) * g) >> 8;
    g_frac += step;
  }
  if (wait && g_under++ < 40) dslog("[bandwidth-bound: memory card] [warning] music: not read in time (%s, at %.1f s)", g_name[g_ctune], g_pos / 44100.0);
}
void mus_block(int set, int k, int fresh, int32_t *acc, int n, int gain) {
  k = resolve(k);
  if (fresh || k != g_ctune || set != g_cset || g_cepoch != g_epoch) {     // (epoch: the files were loaded again)
    g_cepoch = g_epoch; g_cset = set; g_ctune = k; g_pos = 0; g_frac = 2 * 65536; g_a[0] = g_a[1] = g_b[0] = g_b[1] = 0;
    g_rtune = k; __atomic_store_n(&g_req, g_req + 1, __ATOMIC_RELEASE);
  }
  g_gain = gain; g_tail = 3; mix(acc, n, gain);
}
// The game changes from the first part to the loop once per picture: up to two blocks without either of them are not the end.
int mus_tail(int set, int32_t *acc, int n) {
  if (!g_tail || !mus_ready(set, g_ctune) || set != g_cset || g_cepoch != g_epoch) { g_tail = 0; return 0; }
  g_tail--; mix(acc, n, g_gain); return 1;
}
