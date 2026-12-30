#pragma once
// The arithmetic of the game's sprites, apart from the console so that it can be checked on a PC against the original ARM code
// (the C code gives the same vertices, bit by bit): +[ParticleSystem draw:] 0xac64, _QSort 0x9970, _CVSpClear 0x8ffc.
#include <stdint.h>
#include <string.h>
#define SPR_REC   0x4c      // size of a sprite record of the game
#define SPR_MAX   5000      // records per frame, and per drawing list
typedef struct {            // sprite record: only the fields used here have a name
  float x, y, cx, cy;       // 0x00 position, 0x08 centre
  uint16_t pri, f12;        // 0x10 priority
  int16_t img, f16;         // 0x14 image number
  int32_t u, v;             // 0x18 place in the image's sheet area
  float w, h, fx, fy;       // 0x20 size, 0x28 flip (negative = mirrored)
  uint32_t ang, color;      // 0x30 angle (512 = a turn), 0x34 colour
  float zx, zy;             // 0x38 zoom
  uint8_t blend, f41; uint16_t special;   // 0x40, 0x42 (1 = the record is a function to call, not a picture)
  uint32_t fn, arg;         // 0x44, 0x48
} SprRec;
_Static_assert(sizeof(SprRec) == SPR_REC, "sprite record");
typedef struct { int16_t x, y; uint32_t c; float u, v; } SprV;   // the game's own vertex format, 16 bytes
_Static_assert(sizeof(SprV) == 16, "sprite vertex");

static inline int32_t spr_min4(int32_t a, int32_t b, int32_t c, int32_t d) { a = a < b ? a : b; c = c < d ? c : d; return a < c ? a : c; }
static inline int32_t spr_max4(int32_t a, int32_t b, int32_t c, int32_t d) { a = a > b ? a : b; c = c > d ? c : d; return a > c ? a : c; }
// Writes the 4 corners of a sprite in the order P1 P3 P2 P0: as a quad, that is the two triangles (P1 P3 P2) (P1 P2 P0), cut along
// the same diagonal P1-P2 as the game's (P0 P1 P2) (P1 P2 P3). Returns 0 when the sprite is off the 1024x1024 area (not drawn).
static inline int spr_quad(SprV *o, const SprRec *s, float ofx, float ofy, float tw, float th, float rw, float rh, const float *tbl) {
  float X = s->x, Y = s->y, C = s->cx * s->zx, B = s->cy * s->zy, A = C + s->w * s->zx, D = B + s->h * s->zy;
  uint32_t a = s->ang & 511; float c = tbl[a], n = tbl[(a + 128) & 511];
  float cC = c * C, cA = c * A, cB = c * B, cD = c * D, nC = n * C, nA = n * A, nB = n * B, nD = n * D;
  int32_t x0 = (int32_t)(X + (nB + cC)), y0 = (int32_t)(Y + (cB - nC)), x1 = (int32_t)(X + (cA + nB)), y1 = (int32_t)(Y + (cB - nA)),
          x2 = (int32_t)(X + (cC + nD)), y2 = (int32_t)(Y + (cD - nC)), x3 = (int32_t)(X + (cA + nD)), y3 = (int32_t)(Y + (cD - nA));
  if (spr_min4(x0, x1, x2, x3) > 1024 || spr_min4(y0, y1, y2, y3) > 1024 || spr_max4(x0, x1, x2, x3) < 0 || spr_max4(y0, y1, y2, y3) < 0) return 0;
  float u0 = (float)((int32_t)ofx + s->u), v0 = (float)((int32_t)ofy + s->v), u1 = u0 + s->w, v1 = v0 + s->h;
  if (rw > 0) { u0 *= rw; u1 *= rw; } else { u0 /= tw; u1 /= tw; }     // rw, rh: 1 / size when it is a power of two (exact)
  if (rh > 0) { v0 *= rh; v1 *= rh; } else { v0 /= th; v1 /= th; }
  if (s->fx < 0) { float t = u0; u0 = u1; u1 = t; }
  if (s->fy < 0) { float t = v0; v0 = v1; v1 = t; }
  uint32_t k = s->color;
  o[0].x = (int16_t)x1; o[0].y = (int16_t)y1; o[0].c = k; o[0].u = u1; o[0].v = v0;
  o[1].x = (int16_t)x3; o[1].y = (int16_t)y3; o[1].c = k; o[1].u = u1; o[1].v = v1;
  o[2].x = (int16_t)x2; o[2].y = (int16_t)y2; o[2].c = k; o[2].u = u0; o[2].v = v1;
  o[3].x = (int16_t)x0; o[3].y = (int16_t)y0; o[3].c = k; o[3].u = u0; o[3].v = v0;
  return 1;
}
// ---- empty borders (4d) ----
// The GPU spends the same on a transparent pixel as on a painted one, and in the sheets of bullets and bosses 30-40 % of each picture
// is empty border. res/trim.bin says how many empty pixels each picture has at each side (a: transparent; b: transparent or black, for
// the additive blendings). The quad gets smaller and what is painted is the same. Only without rotation.
typedef struct { uint64_t key; uint8_t a[4], b[4]; } SprTrim;   // key: sheet | u << 9 | v << 21 | w << 33 | h << 45 | flags << 58; left, top, right, bottom, in 2 pixels
enum { TRIM_SOLID = 1, TRIM_EMPTY = 2, TRIM_BLACK = 4 };
#define TRIM_SLOTS 65536
#define TRIM_KEY   ((1ull << 57) - 1)
static inline uint32_t trim_hash(uint64_t k) { uint32_t x = (uint32_t)k * 0x9e3779b1u ^ (uint32_t)(k >> 32) * 0x85ebca6bu; return (x ^ x >> 15) & (TRIM_SLOTS - 1); }
static inline const SprTrim *trim_find(const SprTrim *t, int num, int u, int v, int w, int h) {
  uint64_t k = (uint32_t)num | (uint64_t)u << 9 | (uint64_t)v << 21 | (uint64_t)w << 33 | (uint64_t)h << 45;
  for (uint32_t i = trim_hash(k);; i = (i + 1) & (TRIM_SLOTS - 1)) { if (!t[i].key) return 0; if ((t[i].key & TRIM_KEY) == k) return &t[i]; }
}
static inline void trim_insert(SprTrim *t, const SprTrim *e) { uint32_t i = trim_hash(e->key & TRIM_KEY); while (t[i].key) i = (i + 1) & (TRIM_SLOTS - 1); t[i] = *e; }
// Returns 0 when nothing of it would be seen.
static inline int spr_trim(SprV *q, const SprRec *s, const SprTrim *t) {
  int add = s->blend == 1 || s->blend == 5, f = (int)(t->key >> 58);
  if (f & (add ? TRIM_EMPTY | TRIM_BLACK : TRIM_EMPTY)) return 0;
  const uint8_t *p = add ? t->b : t->a; int l = 2 * p[0], u = 2 * p[1], r = 2 * p[2], d = 2 * p[3], w = (int)s->w, h = (int)s->h;
  int W = q[0].x - q[3].x, H = q[1].y - q[0].y; if (W <= 0 || H <= 0) return 1;
  if (s->fx < 0) { int x = l; l = r; r = x; }
  if (s->fy < 0) { int x = u; u = d; d = x; }
  if (l | r) {
    float k = (q[0].u - q[3].u) / (float)W; if (W != w) { l = l * W / w; r = r * W / w; }     // whole pixels of the screen, rounded down
    q[2].x = q[3].x = (int16_t)(q[3].x + l); q[2].u = q[3].u = q[3].u + k * (float)l;
    q[0].x = q[1].x = (int16_t)(q[0].x - r); q[0].u = q[1].u = q[0].u - k * (float)r;
  }
  if (u | d) {
    float k = (q[1].v - q[0].v) / (float)H; if (H != h) { u = u * H / h; d = d * H / h; }
    q[0].y = q[3].y = (int16_t)(q[0].y + u); q[0].v = q[3].v = q[0].v + k * (float)u;
    q[1].y = q[2].y = (int16_t)(q[1].y - d); q[1].v = q[2].v = q[1].v - k * (float)d;
  }
  return q[0].x > q[3].x && q[1].y > q[0].y;
}
static inline float spr_recip(float s) { int32_t i = (int32_t)s; return i > 0 && !(i & (i - 1)) && (float)i == s ? 1.0f / s : 0.0f; }

// The game orders its list of records by (priority, address of the record) with an insertion sort and a quicksort. The list starts in
// ascending address order, so a stable sort by priority gives the same result: two passes of 8 bits. pri(k) = priority of record k.
// key[] and ord[] have n elements; on return ord[] holds the old places in their new order.
static inline void spr_radix(const uint16_t *key, uint16_t *ord, uint16_t *tmp, int n) {
  uint32_t lo[256] = {0}, hi[256] = {0};
  for (int i = 0; i < n; i++) { lo[key[i] & 255]++; hi[key[i] >> 8]++; }
  uint32_t a = 0, b = 0;
  for (int i = 0; i < 256; i++) { uint32_t t = lo[i]; lo[i] = a; a += t; t = hi[i]; hi[i] = b; b += t; }
  for (int i = 0; i < n; i++) tmp[lo[key[i] & 255]++] = (uint16_t)i;
  for (int i = 0; i < n; i++) { uint16_t k = tmp[i]; ord[hi[key[k] >> 8]++] = k; }
}
