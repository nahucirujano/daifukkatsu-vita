// Native sprites of DoDonPachi Resurrection HD (build 2a).
// The game draws every sprite with about 18 Objective-C messages and writes 12 vertices for it (6 of them empty), which vitaGL
// then copies three times. Here the three methods of its drawing list and its sort are replaced by C code that gives the same
// vertices (sprite_core.h, compared with the original code in a CPU emulator), 4 per sprite, sent once per list:
//   -[iphoneOT SetSpriteData:]  a sprite record of the game joins the current list
//   -[iphoneOT GetSpriteData:]  the game gets an object of the list and fills it itself afterwards: it is read when the next one comes
//   -[iphoneOT OtRender:]       draws a list, in runs of the same texture and blending
//   _CVSPSort, _CVSpClear       order and clearing of the frame's records
#include <stdlib.h>
#include <string.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
#include "objc.h"
#include "ds.h"
#include "sprite_core.h"
#include "sprites.h"

#define A_IMAGES   0x3e8594    // -> table of images {?, texture number, x / 2, y / 2}
#define A_TEXTURES 0x3e857c    // -> table of Texture2D objects
#define A_FBOS     0x3e858c    // -> framebuffer of each list
#define A_CURFB    0x3e8578    // -> framebuffer bound, as the game remembers it
#define A_CURTEX   0x3e8574    // -> texture bound, idem
#define A_CURBLEND 0x3e8598    // -> blending mode, idem
#define A_SCRW     0x3e8590
#define A_SCRH     0x3e8584
#define A_SINCOS   0x7a695c    // -> cos(2 pi i / 512)
#define A_BIGCOL   0x3e83c8    // -> byte: colour bytes in the other order
#define A_RECS     0x3e839c    // -> records of the frame
#define A_ORDER    0x3e83a0    // -> list of pointers to them
#define A_COUNT    0x3e83a4    // -> how many
#define PTR(a) (*(volatile uint32_t *)G(a))

typedef struct { SprV *v; SprBatch *b; int nq, nb; const uint8_t *pend; } List;
static List g_l[4];
static int o_work, o_cnt, o_def, o_texc, o_blendc, o_flush, s_tex, s_ox, s_oy, s_tw, s_th, s_rec;   // variables of iphoneOT and iphoneSprite
static struct { uint32_t sprites, culled, batches, lists; uint64_t us, px, cut, solid; } W; static uint32_t g_px, g_px_max;
static SprTrim *g_trim; static uint32_t g_frames; uint32_t g_spr_us;
static float g_tw = -1, g_th = -1, g_rw, g_rh;

static int list_ready(List *l) {
  if (l->v) return 1;
  l->v = malloc((SPR_MAX + 2) * 4 * sizeof(SprV)); l->b = malloc((SPR_MAX + 2) * sizeof(SprBatch));
  if (l->v && l->b) { dslog("sprites: memory for list %d (%u KiB)", (int)(l - g_l), (unsigned)((SPR_MAX + 2) * (4 * sizeof(SprV) + sizeof(SprBatch)) >> 10)); return 1; }
  free(l->v); free(l->b); l->v = NULL; l->b = NULL;
  static int n; if (n++ < 3) dslog("[RAM-bound] [error] sprites: no memory for list %d [memory exhaustion]", (int)(l - g_l));
  return 0;
}
uint32_t sprites_play_fb(void) { const uint32_t *f = (const uint32_t *)(uintptr_t)PTR(A_FBOS); return f ? f[1] : 0; }
static inline int seen_px(const SprV *q) {   // pixels of the quad inside the visible part of the play (rotated: its box)
  int x0 = spr_min4(q[0].x, q[1].x, q[2].x, q[3].x), x1 = spr_max4(q[0].x, q[1].x, q[2].x, q[3].x), y0 = spr_min4(q[0].y, q[1].y, q[2].y, q[3].y), y1 = spr_max4(q[0].y, q[1].y, q[2].y, q[3].y);
  if (x0 < 0) x0 = 0; if (x1 > 480) x1 = 480; if (y0 < 160) y0 = 160; if (y1 > 800) y1 = 800;
  return x1 > x0 && y1 > y0 ? (x1 - x0) * (y1 - y0) : 0;
}
static void trim_load(void) {
  uint32_t n = 0; struct { char m[4]; uint32_t ver, n, z; } h; SceUID fd = sceIoOpen("app0:res/trim.bin", SCE_O_RDONLY, 0); SprTrim *e = NULL;
  if (fd >= 0 && sceIoRead(fd, &h, sizeof h) == sizeof h && !memcmp(h.m, "TRIM", 4) && h.ver == 1 && h.n < TRIM_SLOTS * 3 / 4) {
    uint32_t sz = h.n * sizeof *e; e = malloc(sz); g_trim = calloc(TRIM_SLOTS, sizeof *e);
    if (e && g_trim && sceIoRead(fd, e, sz) == (int)sz) { for (uint32_t i = 0; i < h.n; i++) trim_insert(g_trim, &e[i]); n = h.n; }
    else { free(g_trim); g_trim = NULL; }
    free(e);
  }
  if (fd >= 0) sceIoClose(fd);
  dslog(n ? "[OK] sprites: empty borders of %u pictures known" : "[warning] sprites: res/trim.bin not readable, empty borders are drawn", (unsigned)n);
}
static inline void put(List *l, const SprRec *s, uint32_t tex, float ofx, float ofy, float tw, float th) {
  uint32_t pp = gfx_play_tex();
  if (pp && tex == pp) { ofy -= 160; tw = 480; th = 640; }      // the picture of the play has only its visible part (gl.c, lz_make)
  if (l->nq > SPR_MAX || !list_ready(l)) return;
  int solid = 0;
  if (tw != g_tw) { g_tw = tw; g_rw = spr_recip(tw); }
  if (th != g_th) { g_th = th; g_rh = spr_recip(th); }
  if (!tex || tex == 0xffffffffu) { static int n; if (n++ < 5) dslog("[warning] sprites: image %d has no texture, not drawn", s->img); return; }
  W.sprites++;
  if (!spr_quad(l->v + 4 * l->nq, s, ofx, ofy, tw, th, g_rw, g_rh, (const float *)(uintptr_t)PTR(A_SINCOS))) { W.culled++; return; }
  if (pp && tex == pp && l == &g_l[0]) {     // the picture of the play goes to the game's screen: gl.c zooms to this place
    const SprV *q = l->v + 4 * l->nq;
    gfx_play_rect(spr_min4(q[0].x, q[1].x, q[2].x, q[3].x), spr_min4(q[0].y, q[1].y, q[2].y, q[3].y),
                  spr_max4(q[0].x, q[1].x, q[2].x, q[3].x), spr_max4(q[0].y, q[1].y, q[2].y, q[3].y)); }
  if (pp && l == &g_l[1]) {   // the list of the play: what falls outside the visible 480x640 is not sent
    SprV *q = l->v + 4 * l->nq;
    if (gfx_sd_view()) for (int i = 0; i < 4; i++) { q[i].x &= ~1; q[i].y &= ~1; }   // SD: whole pixels of the 240x320 picture
    if (spr_min4(q[0].x, q[1].x, q[2].x, q[3].x) >= 480 || spr_max4(q[0].x, q[1].x, q[2].x, q[3].x) <= 0 ||
        spr_min4(q[0].y, q[1].y, q[2].y, q[3].y) >= 800 || spr_max4(q[0].y, q[1].y, q[2].y, q[3].y) <= 160) { W.culled++; return; }
    int num, sv = gfx_sd_view(), p0 = seen_px(q);
    if (g_trim && !sv && s->blend != 0 && s->blend != 3 && !(s->ang & 511) && (num = gfx_tex_sheet(tex)) >= 0) {     // empty borders (sprite_core.h)
      const SprTrim *t = trim_find(g_trim, num, (int)ofx + s->u, (int)ofy + s->v, (int)s->w, (int)s->h);
      if (t) {
        if (!spr_trim(q, s, t)) { W.cut += p0; W.culled++; return; }
        uint32_t c = s->color; solid = (t->key >> 58 & TRIM_SOLID) && s->blend == 2 && (*(const uint8_t *)(uintptr_t)PTR(A_BIGCOL) ? c & 255 : c >> 24) == 255;
      }
    }
    int p1 = seen_px(q); W.cut += p0 - p1; W.px += p1; if (solid) W.solid += p1; g_px += p1;
  }
  SprBatch *b = l->nb ? &l->b[l->nb - 1] : NULL;
  if (!b || b->tex != tex || b->blend != s->blend) { b = &l->b[l->nb++]; b->tex = tex; b->blend = s->blend; b->first = l->nq; b->count = 0; b->solid = 1; }
  b->solid &= solid;
  b->count++; l->nq++;
}
static inline void resolve(List *l) {   // the object handed out by GetSpriteData: has been filled by now
  const uint8_t *o = l->pend; if (!o) return; l->pend = NULL;
  float f[4]; memcpy(&f[0], o + s_ox, 4); memcpy(&f[1], o + s_oy, 4); memcpy(&f[2], o + s_tw, 4); memcpy(&f[3], o + s_th, 4);
  put(l, (const SprRec *)(o + s_rec), *(const uint32_t *)(o + s_tex), f[0], f[1], f[2], f[3]);
}
IMPL static id set_sprite(uint8_t *self, SEL c, const SprRec *s) {
  uint32_t k = *(uint32_t *)(self + o_def); if (k > 3) return NULL;
  List *l = &g_l[k]; if (l->pend) resolve(l);
  int32_t *cnt = (int32_t *)(self + o_cnt) + k; if (*cnt > SPR_MAX) return NULL;
  const int32_t *im = ((const int32_t *const *)(uintptr_t)PTR(A_IMAGES))[s->img];
  if (!im || (uintptr_t)im == 0x10) return NULL;
  const int32_t *t = ((const int32_t *const *)(uintptr_t)PTR(A_TEXTURES))[im[1]]; if (!t) return NULL;   // Texture2D: 1 = name, 2 = width, 3 = height
  put(l, s, (uint32_t)t[1], (float)(im[2] * 2), (float)(im[3] * 2), (float)t[2], (float)t[3]);
  ++*cnt; return (id)self;             // (nobody uses the result, except to see that it is not nil)
}
static IMP g_get_orig;
IMPL static id get_sprite(uint8_t *self, SEL c, uint32_t k) {
  if (k > 3) return NULL;
  List *l = &g_l[k]; if (l->pend) resolve(l);
  id o = ((IMPL id (*)(uint8_t *, SEL, uint32_t))g_get_orig)(self, c, k);
  l->pend = (const uint8_t *)o; return o;
}
// Called through a small piece of assembly that aligns the stack: vitaGL needs it.
__attribute__((used)) void sprites_render_c(uint8_t *self, SEL c, uint32_t k) {
  if (k > 3) return;
  int32_t *cnt = (int32_t *)(self + o_cnt) + k; List *l = &g_l[k];
  if (!*cnt) { l->nq = l->nb = 0; l->pend = NULL; return; }
  uint64_t t0 = sceKernelGetProcessTimeWide();
  resolve(l);
  uint32_t fb = ((const uint32_t *)(uintptr_t)PTR(A_FBOS))[k], cur = gfx_cur_fb(); *(uint32_t *)(uintptr_t)PTR(A_CURFB) = cur;
  if (fb != cur) {
    int w = 1024, h = 1024; if (!k) { w = *(int32_t *)(uintptr_t)PTR(A_SCRW); h = *(int32_t *)(uintptr_t)PTR(A_SCRH); }
    gfx_sprites_target(fb, w, h);
  }
  int nb = l->nb;
  if (k == 1) { if (g_px > g_px_max) g_px_max = g_px; g_px = 0; }
  if (nb) {
    if (*(const uint8_t *)(uintptr_t)PTR(A_BIGCOL)) for (int i = 0; i < 4 * l->nq; i++) l->v[i].c = __builtin_bswap32(l->v[i].c);
    gfx_sprites_draw(l->v, l->nq, l->b, nb);
    *(uint32_t *)(uintptr_t)PTR(A_CURTEX) = l->b[nb - 1].tex; *(uint32_t *)(uintptr_t)PTR(A_CURBLEND) = l->b[nb - 1].blend;
  }
  *(int32_t *)(self + o_texc) = nb; *(int32_t *)(self + o_blendc) = nb; *(int32_t *)(self + o_flush) = nb;
  *cnt = 0; l->nq = l->nb = 0;
  W.batches += nb; W.lists++;
  uint32_t us = (uint32_t)(sceKernelGetProcessTimeWide() - t0); W.us += us; g_spr_us += us;
}
// ---------------- order and clearing of the records ----------------
static void sort_c(void) {
  int n = *(int32_t *)(uintptr_t)PTR(A_COUNT); if (n < 2) return;
  const SprRec **o = (const SprRec **)(uintptr_t)PTR(A_ORDER);
  static uint16_t key[SPR_MAX], ord[SPR_MAX], tmp[SPR_MAX]; static const SprRec *old[SPR_MAX];
  int ok = n <= SPR_MAX, same = 1;
  for (int i = 0; ok && i < n; i++) { old[i] = o[i]; key[i] = o[i]->pri; if (i) { if (o[i] <= o[i - 1]) ok = 0; if (key[i] < key[i - 1]) same = 0; } }
  if (!ok) {     // not in the order of their addresses: the game's own sort
    static int lg; if (lg++ < 3) dslog("[warning] sprites: %d records in an unexpected order, sorted by the game's code", n);
    ((IMPL void (*)(int, int))G(0x9970))(0, n - 1); return;
  }
  if (same) return;
  spr_radix(key, ord, tmp, n);
  for (int i = 0; i < n; i++) o[i] = old[ord[i]];
}
static void clear_c(void) {      // the game clears its 5000 records on every frame: only the used ones need it
  int32_t *cp = (int32_t *)(uintptr_t)PTR(A_COUNT); int n = *cp; SprRec *r = (SprRec *)(uintptr_t)PTR(A_RECS);
  if (n > SPR_MAX) n = SPR_MAX;
  for (int i = 0; i < n; i++, r++) { r->x = r->y = r->cx = r->cy = 0; r->pri = 0; r->w = r->h = 0; r->ang = 0; r->special = 0; r->fn = r->arg = 0; }
  *cp = 0;
}
__asm__(".arm\n .align 2\n .global sprites_render_th\n .type sprites_render_th, %function\n sprites_render_th:\n"
        "  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n  ldr r12, =sprites_render_c\n  blx r12\n  mov sp, r4\n  pop {r4, pc}\n .ltorg\n .thumb\n");
void sprites_render_th(void);

// The start of a function of the game (ARM code) becomes a jump to ours. expect = its first word.
int arm_jump(uint32_t vm, uint32_t expect, void *target) {
  uint32_t *p = (uint32_t *)G(vm);
  if (p[0] != expect) { dslog("[warning] unexpected code at game+%#x (%08x): not replaced", (unsigned)vm, (unsigned)p[0]); return 0; }
  p[1] = (uint32_t)(uintptr_t)target; p[0] = 0xe51ff004;   // ldr pc, [pc, #-4]
  return 1;
}
void sprites_patch_code(void) {   // loader.c, before the caches are flushed
  int a = arm_jump(0x9aac, 0xe59f1010, sort_c), b = arm_jump(0x8ffc, 0xe59f305c, clear_c);
  dslog("sprites: native sort %s, native clearing %s", a ? "on" : "OFF", b ? "on" : "OFF");
}
void sprites_hooks(void) {        // after the game's classes are loaded
  Class_t *k = objc_getClass("iphoneOT"); if (!k) { dslog("[warning] sprites: class iphoneOT not found"); return; }
  o_work = G32(0x3b648c); o_cnt = G32(0x3b6490); o_def = G32(0x3b6494); o_texc = G32(0x3b64a0); o_blendc = G32(0x3b64a4); o_flush = G32(0x3b64a8);
  s_tex = G32(0x3b66e0); s_ox = G32(0x3b66e4); s_oy = G32(0x3b66e8); s_tw = G32(0x3b66ec); s_th = G32(0x3b66f0); s_rec = G32(0x3b66f4);
  g_get_orig = class_lookup(k, sel_registerName("GetSpriteData:"));
  if (o_work != 4 || o_cnt != 80004 || o_def != 80020 || s_tex != 4 || s_rec != 24 || !g_get_orig) {
    dslog("[warning] sprites: unexpected layout (%d %d %d %d %d): the game's own drawing stays", o_work, o_cnt, o_def, s_tex, s_rec); return; }
  class_add(k, "SetSpriteData:", set_sprite); class_add(k, "GetSpriteData:", get_sprite); class_add(k, "OtRender:", sprites_render_th);
  trim_load();
  dslog("sprites: native drawing on");
}
volatile int g_sf_check;
void sf_report(void) {            // every 5 s, with the other drawing lines
  extern volatile uint32_t g_mainloop_count; uint32_t f = g_mainloop_count - g_frames; g_frames = g_mainloop_count;
  if (f && W.lists) dslogv("[CPU-bound: one core, main thread] native sprites, per frame: %u sprites (%u off screen), %u runs of the same texture and blending, %u lists; sending them to vitaGL %.2f ms",
                          (unsigned)(W.sprites / f), (unsigned)(W.culled / f), (unsigned)(W.batches / f), (unsigned)(W.lists / f), W.us / 1000.0 / f);
  if (f && W.px) dslogv("[GPU: fill] play picture, per frame: %.2f million pixels painted (%.1f layers), worst frame %.2f (%.1f layers); empty borders left out %.0f %%, painted without blending %.0f %%",
                       W.px / 1e6 / f, W.px / 307200.0 / f, g_px_max / 1e6, g_px_max / 307200.0, 100.0 * W.cut / (W.cut + W.px), 100.0 * W.solid / W.px);
  g_px_max = 0; memset(&W, 0, sizeof W);
}
