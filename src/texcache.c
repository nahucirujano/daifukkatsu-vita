// Converted sprite sheets.
// The game keeps 74 sheets of 2048x2048 (one of 2048x1024) as 16-bit TGA inside data*.bin (XOR with a 4-byte key) and, on the
// iPhone, turns each one into a 32-bit texture: 16 MiB, and a stage needs up to 25 of them. That does not fit in the 112 MiB
// of the Vita's video memory. On the first launch every sheet is converted, on the console, into a smaller format that
// the GPU reads directly, and kept in ux0:data/daifukkatsu/cache/. The files of the game are only read, never changed.
//   TC_HALF  1024x1024, 16-bit: sheets whose pixels are exact 2x2 blocks (checked here pixel by pixel): nothing is lost
//   TC_FULL  2048x2048, 16-bit: the bullets, as they are
//   TC_P8    2048x2048, 8-bit palette (255 colours + transparent)
//   TC_DXT1  2048x2048, DXT1 (UBC1) with 1-bit transparency
// All the sheets have one transparent colour, white (0x7fff): it stays white with alpha 0, because the game multiplies the
// screen by some sprites (glBlendFunc(GL_ZERO, GL_SRC_COLOR)) and there the colour of the transparent pixels counts. DXT1 can
// only store transparent black: gl.c draws those sheets with an alpha test in that blend mode.
// Builds on the Vita and on a PC (gcc -DTEXCACHE_TEST) to check the conversion.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "texcache.h"

#define HOT __attribute__((optimize("O3")))
static const uint8_t KEY[4] = {0x6c, 0x37, 0x51, 0x73};
static const uint16_t SH_HALF[] = {1, 2, 3, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 43}, SH_FULL[] = {35},
                      SH_DXT1[] = {45, 46, 47, 49, 55, 57, 59, 304, 307, 308, 309};
static int in(const uint16_t *t, int n, int v) { for (int i = 0; i < n; i++) if (t[i] == v) return 1; return 0; }
#define IN(t, v) in(t, (int)(sizeof t / sizeof *t), v)
int tc_kind_for(int num) { return IN(SH_HALF, num) ? TC_HALF : IN(SH_FULL, num) ? TC_FULL : IN(SH_DXT1, num) ? TC_DXT1 : TC_P8; }

// decodes the XOR in place; returns 1 when the file is a sheet (uncompressed 16-bit TGA)
static int is_sheet(const uint8_t *h, uint32_t n, int *w, int *ht) {
  uint8_t d[18]; if (n < 18) return 0;
  for (int i = 0; i < 18; i++) d[i] = h[i] ^ KEY[i & 3];
  if (d[0] || d[1] || d[2] != 2 || d[16] != 16) return 0;
  *w = d[12] | d[13] << 8; *ht = d[14] | d[15] << 8;
  return *w >= 8 && *ht >= 8 && *w <= 4096 && *ht <= 4096 && !(*w & 7) && !(*ht & 7) && n >= 18u + (uint32_t)*w * *ht * 2;
}

// ---- 8-bit palette: histogram of the 15-bit colours, median cut, k-means weighted by pixels ----
typedef struct { int lo, hi; } Box;
static HOT int nearest(const int32_t *cr, const int32_t *cg, const int32_t *cb, int n, int r, int g, int b) {
  int32_t dist[256];
  for (int k = 0; k < n; k++) { int32_t a = cr[k] - r, c = cg[k] - g, e = cb[k] - b; dist[k] = a * a + c * c + e * e; }
  int best = 0; for (int k = 1; k < n; k++) if (dist[k] < dist[best]) best = k;
  return best;
}
static int g_axis_shift;   // (qsort has no context: converted under tc_sort_lock)
static int cmp_axis(const void *a, const void *b) {
  int x = (*(const uint16_t *)a >> g_axis_shift) & 31, y = (*(const uint16_t *)b >> g_axis_shift) & 31;
  return x != y ? x - y : *(const uint16_t *)a - *(const uint16_t *)b;
}
#define FX(v) ((v) * 4080 / 31)    // 5-bit value in 1/16 of an 8-bit level
static int make_palette(const uint32_t *hist, uint8_t *pal /* 256 RGBA */, uint8_t *lut /* 32768 */, void (*lock)(int)) {
  uint16_t *u = malloc(32768 * 2); int n = 0; if (!u) return -1;
  for (int c = 0; c < 32768; c++) if (hist[c]) u[n++] = (uint16_t)c;
  memset(pal, 0, 1024); pal[0] = pal[1] = pal[2] = 255;          // entry 0 = transparent white
  int32_t cr[256], cg[256], cb[256]; int nc;
  if (n <= 255) {                                                // nothing is lost
    nc = n; for (int i = 0; i < n; i++) { cr[i] = FX(u[i] >> 10); cg[i] = FX((u[i] >> 5) & 31); cb[i] = FX(u[i] & 31); lut[u[i]] = (uint8_t)(i + 1); }
  } else {
    Box bx[255]; int nb = 1; bx[0] = (Box){0, n};
    while (nb < 255) {   // the box with the most pixels x longest side is cut at its weighted median
      int bi = -1, bs = 0; double bv = -1;
      for (int k = 0; k < nb; k++) {
        if (bx[k].hi - bx[k].lo < 2) continue;
        int mn[3] = {31, 31, 31}, mx[3] = {0, 0, 0}; double wt = 0;
        for (int i = bx[k].lo; i < bx[k].hi; i++) { wt += hist[u[i]]; for (int a = 0; a < 3; a++) { int v = (u[i] >> (a * 5)) & 31; if (v < mn[a]) mn[a] = v; if (v > mx[a]) mx[a] = v; } }
        int ax = 0; for (int a = 1; a < 3; a++) if (mx[a] - mn[a] > mx[ax] - mn[ax]) ax = a;
        int len = mx[ax] - mn[ax]; double v = sqrt(wt) * len * len; if (len && v > bv) { bv = v; bi = k; bs = ax * 5; }
      }
      if (bi < 0) break;
      int lo = bx[bi].lo, hi = bx[bi].hi;
      if (lock) lock(1); g_axis_shift = bs; qsort(u + lo, hi - lo, 2, cmp_axis); if (lock) lock(0);
      double tot = 0, acc = 0; for (int i = lo; i < hi; i++) tot += hist[u[i]];
      int m = lo; while (m < hi - 1 && (acc += hist[u[m]]) * 2 < tot) m++;
      m++; if (m >= hi) m = hi - 1;
      bx[bi].hi = m; bx[nb++] = (Box){m, hi};
    }
    nc = nb;
    for (int k = 0; k < nc; k++) { double w = 0, r = 0, g = 0, b = 0;
      for (int i = bx[k].lo; i < bx[k].hi; i++) { double h = hist[u[i]]; w += h; r += h * FX(u[i] >> 10); g += h * FX((u[i] >> 5) & 31); b += h * FX(u[i] & 31); }
      cr[k] = (int32_t)(r / w + .5); cg[k] = (int32_t)(g / w + .5); cb[k] = (int32_t)(b / w + .5); }
    for (int it = 0; it < 10; it++) {
      double sw[255] = {0}, sr[255] = {0}, sg[255] = {0}, sb[255] = {0};
      for (int i = 0; i < n; i++) {
        int r = FX(u[i] >> 10), g = FX((u[i] >> 5) & 31), b = FX(u[i] & 31), k = nearest(cr, cg, cb, nc, r, g, b); double h = hist[u[i]];
        lut[u[i]] = (uint8_t)(k + 1); sw[k] += h; sr[k] += h * r; sg[k] += h * g; sb[k] += h * b;
      }
      if (it == 9) break;
      for (int k = 0; k < nc; k++) if (sw[k] > 0) { cr[k] = (int32_t)(sr[k] / sw[k] + .5); cg[k] = (int32_t)(sg[k] / sw[k] + .5); cb[k] = (int32_t)(sb[k] / sw[k] + .5); }
    }
  }
  for (int k = 0; k < nc; k++) { uint8_t *p = pal + 4 * (k + 1); p[0] = (uint8_t)((cr[k] + 8) >> 4); p[1] = (uint8_t)((cg[k] + 8) >> 4); p[2] = (uint8_t)((cb[k] + 8) >> 4); p[3] = 255; }
  free(u); return nc;
}

// ---- DXT1: principal axis of the 4x4 block, then least squares ----
static int q5(float v) { int i = (int)(v * (31 / 255.f) + .5f); return i < 0 ? 0 : i > 31 ? 31 : i; }
static int q6(float v) { int i = (int)(v * (63 / 255.f) + .5f); return i < 0 ? 0 : i > 63 ? 63 : i; }
static uint16_t pack565(const float *a) { return (uint16_t)(q5(a[0]) << 11 | q6(a[1]) << 5 | q5(a[2])); }
static void unpack565(uint16_t c, float *o) { int r = c >> 11, g = (c >> 5) & 63, b = c & 31; o[0] = r << 3 | r >> 2; o[1] = g << 2 | g >> 4; o[2] = b << 3 | b >> 2; }
static HOT float fit(float p[][3], int n, uint16_t c0, uint16_t c1, int m3, uint8_t *idx) {
  float c[4][3]; unpack565(c0, c[0]); unpack565(c1, c[1]);
  for (int k = 0; k < 3; k++) { if (m3) c[2][k] = (c[0][k] + c[1][k]) * .5f; else { c[2][k] = (2 * c[0][k] + c[1][k]) * (1 / 3.f); c[3][k] = (c[0][k] + 2 * c[1][k]) * (1 / 3.f); } }
  float E = 0; int m = m3 ? 3 : 4;
  for (int i = 0; i < n; i++) { float be = 1e30f; int bi = 0;
    for (int j = 0; j < m; j++) { float a = p[i][0] - c[j][0], b = p[i][1] - c[j][1], d = p[i][2] - c[j][2], s = a * a + b * b + d * d; if (s < be) { be = s; bi = j; } }
    E += be; idx[i] = (uint8_t)bi; }
  return E;
}
static HOT void dxt1_block(const uint16_t *s, int stride, uint8_t *out) {
  float p[16][3]; uint8_t pos[16]; int n = 0;
  for (int i = 0; i < 16; i++) { uint16_t z = s[(i >> 2) * stride + (i & 3)];
    if (z >> 15) { p[n][0] = (z >> 10 & 31) * (255 / 31.f); p[n][1] = (z >> 5 & 31) * (255 / 31.f); p[n][2] = (z & 31) * (255 / 31.f); pos[n++] = (uint8_t)i; } }
  if (!n) { memset(out, 0, 4); memset(out + 4, 0xff, 4); return; }
  float m[3] = {0}, C[6] = {0}, inv = 1.f / n;
  for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) m[k] += p[i][k] * inv;
  for (int i = 0; i < n; i++) { float r = p[i][0] - m[0], g = p[i][1] - m[1], b = p[i][2] - m[2]; C[0] += r * r; C[1] += r * g; C[2] += r * b; C[3] += g * g; C[4] += g * b; C[5] += b * b; }
  float d[3] = {.6f, .7f, .5f};
  for (int t = 0; t < 8; t++) { float a = C[0] * d[0] + C[1] * d[1] + C[2] * d[2], b = C[1] * d[0] + C[3] * d[1] + C[4] * d[2], e = C[2] * d[0] + C[4] * d[1] + C[5] * d[2], l = sqrtf(a * a + b * b + e * e);
    if (l < 1e-6f) break; l = 1 / l; d[0] = a * l; d[1] = b * l; d[2] = e * l; }
  float lo = 1e30f, hi = -1e30f;
  for (int i = 0; i < n; i++) { float t = (p[i][0] - m[0]) * d[0] + (p[i][1] - m[1]) * d[1] + (p[i][2] - m[2]) * d[2]; if (t < lo) lo = t; if (t > hi) hi = t; }
  float be = 1e30f; uint16_t b0 = 0, b1 = 0; uint8_t bi[16] = {0}; int bm = 1;
  for (int mode = n < 16; mode < 2; mode++) {            // mode 1 = 3 colours (+ transparent); an opaque block may use it too
    float a[3], b[3]; for (int k = 0; k < 3; k++) { a[k] = m[k] + d[k] * hi; b[k] = m[k] + d[k] * lo; }
    for (int it = 0; it < 4; it++) {
      uint8_t id[16]; uint16_t c0 = pack565(a), c1 = pack565(b); float E = fit(p, n, c0, c1, mode, id);
      if (E < be) { be = E; b0 = c0; b1 = c1; bm = mode; memcpy(bi, id, 16); } else if (it) break;
      static const float W4[4] = {1, 0, 2 / 3.f, 1 / 3.f}, W3[4] = {1, 0, .5f, 0}; const float *W = mode ? W3 : W4;
      float aa = 0, ab = 0, bb = 0, X[3] = {0}, Y[3] = {0};
      for (int i = 0; i < n; i++) { float t = W[id[i]], u = 1 - t; aa += t * t; ab += t * u; bb += u * u; for (int k = 0; k < 3; k++) { X[k] += t * p[i][k]; Y[k] += u * p[i][k]; } }
      float D = aa * bb - ab * ab; if (fabsf(D) < 1e-5f) break; D = 1 / D;
      for (int k = 0; k < 3; k++) { a[k] = (X[k] * bb - Y[k] * ab) * D; b[k] = (Y[k] * aa - X[k] * ab) * D; }
    }
  }
  // the order of the two colours selects the mode: c0 > c1 = 4 colours, c0 <= c1 = 3 colours and transparent
  static const uint8_t SW4[4] = {1, 0, 3, 2}, SW3[4] = {1, 0, 2, 3}; const uint8_t *sw = NULL;
  if (!bm && b0 == b1) { bm = 1; memset(bi, 0, 16); }
  if (!bm && b0 < b1) sw = SW4; if (bm && b0 > b1) sw = SW3;
  if (sw) { uint16_t t = b0; b0 = b1; b1 = t; for (int i = 0; i < n; i++) bi[i] = sw[bi[i]]; }
  uint32_t ix = n < 16 ? 0xffffffffu : 0;
  for (int i = 0; i < n; i++) { ix &= ~(3u << (2 * pos[i])); ix |= (uint32_t)bi[i] << (2 * pos[i]); }
  out[0] = (uint8_t)b0; out[1] = b0 >> 8; out[2] = (uint8_t)b1; out[3] = b1 >> 8; memcpy(out + 4, &ix, 4);
}

// Converts one data*.bin (raw file, changed in place). Returns the size of *out (header + data) or 0.
uint16_t *tc_decode(uint8_t *f, uint32_t n, int *pw, int *ph) {
  int w, h; if (!is_sheet(f, n, &w, &h)) return NULL;
  uint32_t px = (uint32_t)w * h; uint16_t *s = malloc(px * 2); if (!s) return NULL; *pw = w; *ph = h;
  uint8_t hd[20]; for (int i = 0; i < 20; i++) hd[i] = f[i] ^ KEY[i & 3];
  int topdown = hd[17] & 0x20;
  // pixels start at byte 18, so the key is turned by 2; rows are stored from the bottom, the textures of the game from the top
  uint16_t k0 = (uint16_t)(KEY[2] | KEY[3] << 8), k1 = (uint16_t)(KEY[0] | KEY[1] << 8);
  for (int y = 0; y < h; y++) {
    const uint8_t *r = f + 18 + (size_t)(topdown ? y : h - 1 - y) * w * 2; uint16_t *o = s + (size_t)y * w; memcpy(o, r, w * 2);
    for (int x = 0; x < w; x += 2) { o[x] ^= k0; o[x + 1] ^= k1; }       // (rows are a multiple of 4 bytes)
  }
  return s;
}
// The SD sheet: the pictures of the SD version put where the HD sheet has them, at half its size. What has no partner there (it is cut in
// another way, or was drawn again) is the HD picture reduced to a half: average of the opaque pixels of each 2x2.
uint32_t tc_build_sd(uint16_t *hd, int w, int h, const SdMapRect *r, int nr, uint16_t *(*sheet)(void *, int, int *, int *), void *arg, uint8_t **out) {
  int tw = w / 2, th = h / 2; uint32_t size = (uint32_t)tw * th * 2; *out = NULL;
  uint8_t *b = malloc(sizeof(TcHeader) + size); if (!b) return 0;
  uint16_t *o = (uint16_t *)(b + sizeof(TcHeader));
  for (int y = 0; y < th; y++) for (int x = 0; x < tw; x++) {
    const uint16_t *p = hd + (size_t)2 * y * w + 2 * x; const uint16_t q[4] = {p[0], p[1], p[w], p[w + 1]}; int n = 0, cr = 0, cg = 0, cb = 0;
    for (int i = 0; i < 4; i++) if (q[i] >> 15) { n++; cr += q[i] >> 10 & 31; cg += q[i] >> 5 & 31; cb += q[i] & 31; }
    o[(size_t)y * tw + x] = n < 2 ? 0x7fff : (uint16_t)(0x8000 | (cr + n / 2) / n << 10 | (cg + n / 2) / n << 5 | (cb + n / 2) / n);
  }
  for (int i = 0; i < nr; i++) {
    int sw, sh, sx = r[i].src & 1023, sy = r[i].src >> 10 & 1023; const uint16_t *s = sheet(arg, r[i].src >> 20, &sw, &sh);
    if (!s || sx + r[i].w > sw || sy + r[i].h > sh || r[i].x + r[i].w > tw || r[i].y + r[i].h > th) { if (s) continue; free(b); return 0; }
    for (int y = 0; y < r[i].h; y++) { const uint16_t *p = s + (size_t)(sy + y) * sw + sx; uint16_t *d = o + (size_t)(r[i].y + y) * tw + r[i].x;
      for (int x = 0; x < r[i].w; x++) d[x] = p[x] >> 15 ? p[x] : 0x7fff; }
  }
  for (uint32_t i = 0; i < size / 2; i++) o[i] = (uint16_t)(o[i] << 1 | o[i] >> 15);     // ARGB1555 -> RGBA5551
  TcHeader H; memset(&H, 0, sizeof H); memcpy(H.magic, "DFTX", 4); H.version = TC_VERSION; H.kind = TC_HALF; H.w = w; H.h = h; H.tw = tw; H.th = th; H.size = size;
  memcpy(b, &H, sizeof H); *out = b; return sizeof H + size;
}
uint32_t tc_convert(uint8_t *f, uint32_t n, int kind, uint8_t **out, void (*lock)(int)) {
  int w, h; *out = NULL; uint16_t *s = tc_decode(f, n, &w, &h); if (!s) return 0;
  uint32_t px = (uint32_t)w * h;
  int tw = w, th = h; uint32_t size;
  if (kind == TC_HALF) {
    int same = 1;
    for (int y = 0; y < h && same; y += 2) { const uint16_t *a = s + (size_t)y * w, *b = a + w; for (int x = 0; x < w; x += 2) if (a[x] != a[x + 1] || a[x] != b[x] || a[x] != b[x + 1]) { same = 0; break; } }
    if (same) { tw = w / 2; th = h / 2; } else kind = TC_P8;
  }
  size = kind == TC_HALF || kind == TC_FULL ? (uint32_t)tw * th * 2 : kind == TC_DXT1 ? px / 2 : px + 1024;
  uint8_t *b = malloc(sizeof(TcHeader) + size); if (!b) { free(s); return 0; }
  uint8_t *d = b + sizeof(TcHeader);
  if (kind == TC_HALF || kind == TC_FULL) {
    uint16_t *o = (uint16_t *)d; int st = kind == TC_HALF ? 2 : 1;
    for (int y = 0; y < th; y++) { const uint16_t *a = s + (size_t)y * st * w; for (int x = 0; x < tw; x++) { uint16_t z = a[x * st]; *o++ = (uint16_t)(z << 1 | z >> 15); } }   // ARGB1555 -> RGBA5551
  } else if (kind == TC_DXT1) {
    for (int y = 0; y < h; y += 4) for (int x = 0; x < w; x += 4) { dxt1_block(s + (size_t)y * w + x, w, d); d += 8; }
  } else {
    uint32_t *hist = calloc(32768, 4); uint8_t *lut = calloc(1, 32768);
    if (!hist || !lut) { free(hist); free(lut); free(s); free(b); return 0; }
    for (uint32_t i = 0; i < px; i++) if (s[i] >> 15) hist[s[i] & 32767]++;
    int nc = make_palette(hist, d, lut, lock); uint8_t *o = d + 1024;
    if (nc >= 0) for (uint32_t i = 0; i < px; i++) o[i] = s[i] >> 15 ? lut[s[i] & 32767] : 0;
    free(hist); free(lut); if (nc < 0) { free(s); free(b); return 0; }
  }
  free(s);
  TcHeader H; memset(&H, 0, sizeof H); memcpy(H.magic, "DFTX", 4); H.version = TC_VERSION; H.kind = (uint32_t)kind; H.w = w; H.h = h; H.tw = tw; H.th = th; H.size = size;
  memcpy(b, &H, sizeof H); *out = b; return sizeof H + size;
}

// ---- is the file the right one? ----
// A copy by FTP can leave a file of the right size with a piece repeated or lost inside: the ground of Stage 4 had black holes because of
// one. Every sheet is compared with the CRC-32 of the game's own file before it is converted.
#include "sheetcrc.h"
static uint32_t g_crct[256];
static void crc_init(void) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xedb88320u : c >> 1; g_crct[i] = c; } }
static HOT uint32_t crc_of(const uint8_t *p, uint32_t n) { uint32_t c = ~0u; while (n--) c = c >> 8 ^ g_crct[(c ^ *p++) & 255]; return ~c; }
static int sheet_good(int num, const uint8_t *f, uint32_t n) {
  for (int i = 0; i < SHEETS_N; i++) if (g_sheetcrc[i].num == num) return n == g_sheetcrc[i].size && crc_of(f, n) == g_sheetcrc[i].crc;
  return 1;
}

#ifdef TEXCACHE_TEST
int main(int c, char **v) {
  FILE *f = fopen(v[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); uint8_t *b = malloc(n), *o; if (fread(b, 1, n, f) != (size_t)n) return 1; fclose(f);
  uint32_t r = tc_convert(b, (uint32_t)n, atoi(v[2]) < 0 ? tc_kind_for(atoi(v[4])) : atoi(v[2]), &o, NULL); if (!r) { puts("not a sheet"); return 2; }
  f = fopen(v[3], "wb"); fwrite(o, 1, r, f); fclose(f); return 0;
}
#else
// ==================== console side ====================
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include "ds.h"
#include "objc.h"
#define CACHE GAME_DIR "/cache"
#define DONE_FILE CACHE "/ready.txt"
#define MAX_SHEETS 128
static int g_list[MAX_SHEETS], g_nlist, g_ready;
#include "ahead.h"
static volatile int g_next, g_fail, g_done; static SceKernelLwMutexWork g_smx;
static void sort_lock(int on) { if (on) sceKernelLockLwMutex(&g_smx, 1, NULL); else sceKernelUnlockLwMutex(&g_smx, 1); }
#define CACHE_SD GAME_DIR "/cache_sd"
#define DONE_SD CACHE_SD "/ready.txt"
#define APP_SD GAME_DIR "/app_sd"
static void cache_path(int num, int sd, char *p, int n) { snprintf(p, n, "%s/data%04d.dft", sd ? CACHE_SD : CACHE, num); }
void tc_sheet_path(int num, int sd, char *p, int n) { cache_path(num, sd, p, n); }
static uint8_t *load(const char *path, uint32_t *n) {
  SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0); if (fd < 0) return NULL;
  int sz = (int)sceIoLseek(fd, 0, SCE_SEEK_END); sceIoLseek(fd, 0, SCE_SEEK_SET);
  uint8_t *b = sz > 0 ? malloc(sz) : NULL; if (b && sceIoRead(fd, b, sz) != sz) { free(b); b = NULL; }
  sceIoClose(fd); *n = (uint32_t)sz; return b;
}
static int store(int num, int sd, uint8_t *o, uint32_t n) {   // whole or not at all; frees o
  char p[96], tmp[100]; cache_path(num, sd, p, sizeof p); snprintf(tmp, sizeof tmp, "%s.tmp", p);
  SceUID fd = sceIoOpen(tmp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  int w = fd >= 0 ? sceIoWrite(fd, o, n) : fd; if (fd >= 0) sceIoClose(fd); free(o);
  if (w != (int)n) { sceIoRemove(tmp); return 0; }
  sceIoRemove(p); return sceIoRename(tmp, p) >= 0;
}
static int g_bad[MAX_SHEETS]; static volatile int g_nbad, g_anyway;   // damaged or missing sheets; 1 = the user plays with them all the same
static int convert_one(int num) {   // 1 = done, 0 = it could not be done, -1 = the game's file is damaged or missing
  char p[96]; snprintf(p, sizeof p, GAME_DIR "/app/data%04d.bin", num);
  uint32_t n = 0; uint8_t *f = load(p, &n), *o;
  if (!g_anyway && (!f || !sheet_good(num, f, n))) {      // read once more: the damage could be of the reading
    SceIoStat st; if (!f && sceIoGetstat(p, &st) >= 0 && st.st_size > 0) return 0;      // (it is there, but there was no memory for it)
    free(f); f = load(p, &n); if (!f || !sheet_good(num, f, n)) { free(f); return -1; }
  }
  if (!f) return 0;
  uint32_t r = tc_convert(f, n, tc_kind_for(num), &o, sort_lock); free(f); if (!r) return 0;
  return store(num, 0, o, r);
}
static int worker(SceSize a, void *b) {
  for (;;) {
    int i = __sync_fetch_and_add(&g_next, 1); if (i >= g_nlist) break;
    int r = convert_one(g_list[i]);
    if (r < 0) { g_bad[__sync_fetch_and_add(&g_nbad, 1)] = g_list[i]; dslog("[error] data%04d.bin is damaged or missing", g_list[i]); }
    else if (!r) { __sync_fetch_and_add(&g_fail, 1); dslog("[error] sheet data%04d.bin could not be converted (memory card full, or not enough memory?)", g_list[i]); }
    __sync_fetch_and_add(&g_done, 1);
  }
  return sceKernelExitDeleteThread(0);
}
static int cache_ok_(int num, int sd) {   // a finished file of this version
  char p[96]; cache_path(num, sd, p, sizeof p); SceUID fd = sceIoOpen(p, SCE_O_RDONLY, 0); if (fd < 0) return 0;
  TcHeader h; int r = sceIoRead(fd, &h, sizeof h); int64_t sz = sceIoLseek(fd, 0, SCE_SEEK_END); sceIoClose(fd);
  return r == (int)sizeof h && !memcmp(h.magic, "DFTX", 4) && h.version == TC_VERSION && sz == (int64_t)(sizeof h + h.size);
}
static int cache_ok(int num) { return cache_ok_(num, 0); }

// ---- the SD sheets ----
static uint8_t *g_map; static const uint16_t *g_mfile; static const SdMapSheet *g_msheet; static const SdMapRect *g_mrect; static int g_mn, g_mfn, g_sd_ready;
int tc_sd_ready(void) { return g_sd_ready; }
int tc_sd_has(int num) { if (!g_sd_ready) return 0; for (int i = 0; i < g_mn; i++) if (g_msheet[i].num == num) return 1; return 0; }
static int map_load(void) {
  uint32_t n; g_map = load("app0:res/sdmap.bin", &n); if (!g_map) return 0;
  const SdMapHeader *h = (const SdMapHeader *)g_map; if (n < sizeof *h || memcmp(h->magic, "SDMP", 4)) return 0;
  g_mn = h->sheets; g_mfn = h->files; g_mfile = (const uint16_t *)(h + 1); g_msheet = (const SdMapSheet *)(g_mfile + g_mfn); g_mrect = (const SdMapRect *)(g_msheet + g_mn);
  return h->version;
}
typedef struct { uint16_t *px[64]; int w[64], h[64]; } SdOpen;     // the SD files that one sheet needs
static uint16_t *sd_sheet(void *a, int f, int *w, int *h) {
  SdOpen *o = a; if (f >= g_mfn || f >= 64) return NULL;
  if (!o->px[f]) { char p[96]; uint32_t n; snprintf(p, sizeof p, APP_SD "/data%04d.bin", g_mfile[f]); uint8_t *b = load(p, &n); if (!b) return NULL;
    o->px[f] = tc_decode(b, n, &o->w[f], &o->h[f]); free(b); }
  *w = o->w[f]; *h = o->h[f]; return o->px[f];
}
static int build_one(int k) {
  char p[96]; snprintf(p, sizeof p, GAME_DIR "/app/data%04d.bin", g_msheet[k].num); uint32_t n; uint8_t *f = load(p, &n), *o; if (!f) return 0;
  int w, h; uint16_t *s = tc_decode(f, n, &w, &h); free(f); if (!s) return 0;
  SdOpen *so = calloc(1, sizeof *so); uint32_t r = so ? tc_build_sd(s, w, h, g_mrect + g_msheet[k].first, g_msheet[k].rects, sd_sheet, so, &o) : 0;
  if (so) for (int i = 0; i < 64; i++) free(so->px[i]);
  free(so); free(s); return r ? store(g_msheet[k].num, 1, o, r) : 0;
}
static int sd_worker(SceSize a, void *b) {
  for (;;) {
    int i = __sync_fetch_and_add(&g_next, 1); if (i >= g_nlist) break;
    if (!build_one(g_list[i])) { __sync_fetch_and_add(&g_fail, 1); dslog("[error] SD sheet data%04d could not be made (memory card full, or a file of app_sd is damaged?)", g_msheet[g_list[i]].num); }
    __sync_fetch_and_add(&g_done, 1);
  }
  return sceKernelExitDeleteThread(0);
}
static void sd_prepare(void) {
  int ver = map_load(); if (!ver) { dslog("[error] graphics SD: res/sdmap.bin not readable"); return; }
  { char b[32] = {0}; SceUID fd = sceIoOpen(DONE_SD, SCE_O_RDONLY, 0); if (fd >= 0) { sceIoRead(fd, b, 31); sceIoClose(fd); int v = 0, n = 0;
      if (sscanf(b, "%d %d", &v, &n) == 2 && v == ver && n == g_mn) { g_sd_ready = 1; dslog("[OK] graphics SD: %d sheets ready", n); return; } } }
  int have = 0, miss = -1;
  for (int i = 0; i < g_mfn; i++) { char p[96]; SceIoStat st; snprintf(p, sizeof p, APP_SD "/data%04d.bin", g_mfile[i]); if (sceIoGetstat(p, &st) >= 0) have++; else if (miss < 0) miss = g_mfile[i]; }
  if (!have) { dslog("graphics SD: not installed (optional: the %d files of the SD version go in " APP_SD ")", g_mfn); return; }
  if (have < g_mfn) { dslog("[warning] graphics SD: %d of %d files in " APP_SD ", the first one missing is data%04d.bin", have, g_mfn, miss); return; }
  sceIoMkdir(CACHE_SD, 0777); g_nlist = 0;
  // the sheets made by an earlier table are made again; an interrupted launch goes on with what is missing
  char vp[96]; snprintf(vp, sizeof vp, CACHE_SD "/version.txt"); int old = 0; { char b[16] = {0}; SceUID fd = sceIoOpen(vp, SCE_O_RDONLY, 0); if (fd >= 0) { sceIoRead(fd, b, 15); sceIoClose(fd); old = atoi(b); } }
  if (old != ver) { for (int i = 0; i < g_mn; i++) { char p[96]; cache_path(g_msheet[i].num, 1, p, sizeof p); sceIoRemove(p); }
    char b[16]; int n = snprintf(b, sizeof b, "%d\n", ver); SceUID fd = sceIoOpen(vp, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); if (fd >= 0) { sceIoWrite(fd, b, n); sceIoClose(fd); } }
  for (int i = 0; i < g_mn; i++) if (!cache_ok_(g_msheet[i].num, 1)) g_list[g_nlist++] = i;
  if (g_nlist) {
    dslog(" "); dslog("Preparing %d sheets of SD graphics. This is done only once (about 100 MB of the memory card). Please wait...", g_nlist);
    int clk = scePowerGetArmClockFrequency(); scePowerSetArmClockFrequency(444);
    uint64_t t0 = sceKernelGetProcessTimeWide(); g_next = g_done = g_fail = 0; int nth = 0;
    for (int c = 0; c < 2; c++) { SceUID t = sceKernelCreateThread("sd_worker", sd_worker, 0x10000100, 0x10000, 0, 0x10000 << c, NULL); if (t >= 0 && sceKernelStartThread(t, 0, NULL) >= 0) nth++; }
    if (!nth) { dslog("[CPU-bound] [error] graphics SD: the worker threads could not be started"); return; }
    int last = 0; while (g_done < g_nlist) { sceKernelDelayThread(200000); int d = g_done; if (d / 5 != last / 5) dslog("graphics SD: %d of %d", d, g_nlist); last = d; sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND); }
    sceKernelDelayThread(100000); scePowerSetArmClockFrequency(clk);
    dslog("%s graphics SD: %d sheets made in %.0f s, %d failed", g_fail ? "[error]" : "[OK]", g_nlist - g_fail, (sceKernelGetProcessTimeWide() - t0) / 1e6, g_fail);
  }
  if (g_fail) return;
  g_sd_ready = 1; { char b[32]; int n = snprintf(b, sizeof b, "%d %d\n", ver, g_mn); SceUID fd = sceIoOpen(DONE_SD, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); if (fd >= 0) { sceIoWrite(fd, b, n); sceIoClose(fd); } }
}
static void hd_prepare(void);
// Called by main() before the game is loaded (text screen). Interrupted? The next launch goes on with what is missing.
void tc_prepare(void) { hd_prepare(); if (g_ready) sd_prepare(); }
#define CHECK_FILE CACHE "/checked.txt"      // the sheets here were made with the check of the files (the builds before it have none)
#define BAD_FILE   CACHE "/damaged.txt"      // sheets made from damaged files because the user wanted to play: made again at each launch
static void put_text(const char *path, const char *t) { SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777); if (fd >= 0) { sceIoWrite(fd, t, strlen(t)); sceIoClose(fd); } }
static int get_text(const char *path, char *b, int n) { SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0); if (fd < 0) return 0; int r = sceIoRead(fd, b, n - 1); sceIoClose(fd); b[r > 0 ? r : 0] = 0; return 1; }
static void drop(int num) {   // the converted sheet, and the SD one made with it (only if its file is there to make it again)
  char p[96]; SceIoStat st; cache_path(num, 0, p, sizeof p); sceIoRemove(p);
  snprintf(p, sizeof p, APP_SD "/data%04d.bin", num); if (sceIoGetstat(p, &st) < 0) return;
  cache_path(num, 1, p, sizeof p); if (sceIoRemove(p) >= 0) sceIoRemove(DONE_SD);
}
static void convert_list(void) {
  int clk = scePowerGetArmClockFrequency(); scePowerSetArmClockFrequency(444);
  uint64_t t0 = sceKernelGetProcessTimeWide(); g_next = g_done = g_fail = g_nbad = 0;
  int nth = 0;
  for (int c = 0; c < 3; c++) { SceUID t = sceKernelCreateThread("tc_worker", worker, 0x10000100, 0x10000, 0, 0x10000 << c, NULL); if (t >= 0 && sceKernelStartThread(t, 0, NULL) >= 0) nth++; }
  if (!nth) { dslog("[CPU-bound] [error] graphics: the worker threads could not be started"); g_fail = g_nlist; scePowerSetArmClockFrequency(clk); return; }
  int last = 0; while (g_done < g_nlist) { sceKernelDelayThread(200000); int d = g_done; if (d / 5 != last / 5) dslog("graphics: %d of %d", d, g_nlist); last = d; sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND); }
  sceKernelDelayThread(100000); scePowerSetArmClockFrequency(clk);
  dslog("%s graphics: %d sheets converted in %.0f s on %d cores, %d failed, %d damaged or missing", g_fail || g_nbad ? "[error]" : "[OK]", g_nlist - g_fail - g_nbad, (sceKernelGetProcessTimeWide() - t0) / 1e6, nth, g_fail, g_nbad);
}
static int ask_damaged(void) {   // 1 = play all the same; START leaves
  dslog_clear(); dslog("%d FILE%s OF THE GAME DAMAGED OR MISSING:", g_nbad, g_nbad == 1 ? "" : "S");
  for (int i = 0; i < g_nbad && i < 12; i++) dslog("    data%04d.bin", g_bad[i]);
  if (g_nbad > 12) dslog("    ... and %d more (all of them are in log.txt)", g_nbad - 12);
  dslog(" "); dslog("Copy %s again to", g_nbad == 1 ? "it" : "them"); dslog("    " GAME_DIR "/app/"); dslog("and open the game.");
  dslog("With FTP, use the binary mode; USB is safer.");
  dslog(" "); dslog("START: exit    X: play anyway (with broken graphics)"); dslog_flush();
  SceCtrlData c; do { sceKernelDelayThread(50000); sceCtrlPeekBufferPositive(0, &c, 1); } while (c.buttons & (SCE_CTRL_START | SCE_CTRL_CROSS));
  for (;;) { sceKernelDelayThread(50000); sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND); sceCtrlPeekBufferPositive(0, &c, 1);
    if (c.buttons & SCE_CTRL_CROSS) return 1;
    if (c.buttons & SCE_CTRL_START) return 0; }
}
static void hd_prepare(void) {
  char b[1024]; SceIoStat st; sceIoMkdir(CACHE, 0777); crc_init();
  if (sceIoGetstat(CHECK_FILE, &st) < 0) {
    if (get_text(DONE_FILE, b, sizeof b)) dslog("graphics: made before the files were checked, they are made again");
    sceIoRemove(DONE_FILE); for (int i = 0; i < SHEETS_N; i++) { char p[96]; cache_path(g_sheetcrc[i].num, 0, p, sizeof p); sceIoRemove(p); }
    put_text(CHECK_FILE, "1\n");
  }
  if (get_text(BAD_FILE, b, sizeof b)) { for (char *s = strtok(b, " \n"); s; s = strtok(NULL, " \n")) drop(atoi(s)); sceIoRemove(DONE_FILE); sceIoRemove(BAD_FILE); }
  if (get_text(DONE_FILE, b, sizeof b)) { int v = 0, n = 0; if (sscanf(b, "%d %d", &v, &n) == 2 && v == TC_VERSION && n > 0) { g_ready = 1; dslog("[OK] graphics cache: %d sheets ready", n); return; } }
  int there = 0; g_nlist = 0;
  for (int i = 0; i < SHEETS_N; i++) {
    char p[96]; snprintf(p, sizeof p, GAME_DIR "/app/data%04d.bin", g_sheetcrc[i].num); if (sceIoGetstat(p, &st) >= 0) there++;
    if (!cache_ok(g_sheetcrc[i].num)) g_list[g_nlist++] = g_sheetcrc[i].num;
  }
  if (!there && g_nlist) { dslog("[error] no graphics found in " GAME_DIR "/app (copy the contents of " GAME_EXE ".app there)"); return; }
  if (g_nlist) {
    dslog(" "); dslog("First launch: checking and preparing %d of %d sheets of graphics for the Vita.", g_nlist, SHEETS_N);
    dslog("This takes some minutes, only once, and about 240 MB of the memory card. Please wait...");
    sceKernelCreateLwMutex(&g_smx, "tcsort", 2, 0, NULL); convert_list();
    if (g_nbad) {
      int nb = g_nbad, fail = g_fail; for (int i = 0; i < nb; i++) drop(g_bad[i]);
      if (!ask_damaged()) { dslog("graphics: left to copy the files again"); dslog_flush(); sceKernelExitProcess(0); }
      int k = 0; for (int i = 0; i < nb; i++) k += snprintf(b + k, sizeof b - k, "%d\n", g_bad[i]);
      put_text(BAD_FILE, b); dslog("[warning] graphics: playing with %d damaged or missing files", nb);
      memcpy(g_list, g_bad, nb * sizeof *g_list); g_nlist = nb; g_anyway = 1; convert_list(); g_fail += fail;
      g_ready = 1; return;                                 // without DONE_FILE: they are checked again at the next launch
    }
  }
  if (!g_fail) { snprintf(b, sizeof b, "%d %d\n", TC_VERSION, SHEETS_N); put_text(DONE_FILE, b); }
  g_ready = 1;   // sheets that are missing are loaded the iPhone way (slow and big): logged when it happens
}

// ---- the game's loader ----
// +[filemanager FileManagerLoadTexture:] = path of data*.bin -> _FileManagerLoadData: (reads and decodes 8 MiB) ->
// -[Texture2D initWithData:] (TGA -> UIImage -> 32-bit texture; releases the data). With a converted sheet the first step
// returns the path itself and the second uploads the converted file. The size reported to the game stays 2048: it divides the
// texture coordinates by it.
static IMP g_ld_orig, g_iw_orig; static uint32_t g_vm_id, g_vm_w, g_vm_h; static uint32_t g_vram, g_count;
static int num_of(id path) { const char *p = path ? nsstring_utf8(path) : NULL, *b = p ? strrchr(p, '/') : NULL; int n; return b && sscanf(b + 1, "data%4d.bin", &n) == 1 && strlen(b + 1) == 12 ? n : -1; }
static int is_string(id o) { for (Class_t *c = o ? o->isa : NULL; c; c = c->superclass) if (c == g_cls_NSString) return 1; return 0; }
uint8_t *tc_load_sheet(int num, int sd, TcHeader *H, uint8_t **data) {
  char p[96]; cache_path(num, sd, p, sizeof p); uint32_t n = 0; uint8_t *b = ahead_take(num, sd ? AHEAD_SD : AHEAD_HD, &n);
  if (!b) { ahead_hold(1); b = load(p, &n); ahead_hold(-1); }
  if (b && n >= sizeof *H) { memcpy(H, b, sizeof *H); *data = b + sizeof *H; if (n == sizeof *H + H->size) return b; }
  dslog("[error] sheet data%04d%s could not be read from the cache (%u bytes) [RAM-bound: memory exhaustion, or a damaged file]", num, sd ? " (SD)" : "", (unsigned)n); free(b); return NULL;
}
IMPL static id h_loadData(id self, SEL c, id path) {
  int n = g_ready ? num_of(path) : -1;
  if (n >= 0 && cache_ok(n)) return objc_retain_(path);
  if (n >= 0) dslog("[VMEM-bound] [warning] data%04d.bin has no converted sheet: loaded as on the iPhone (32-bit, 16 MiB of video memory)", n);
  return ((IMPL id (*)(id, SEL, id))g_ld_orig)(self, c, path);
}
uint32_t gfx_tex_from_cache(const TcHeader *h, const void *data, int num, int sd); int gfx_sd_wanted(void);   // gl.c
IMPL static id h_initWithData(id self, SEL c, id data) {
  if (!is_string(data)) return ((IMPL id (*)(id, SEL, id))g_iw_orig)(self, c, data);
  int num = num_of(data), sd = gfx_sd_wanted() && tc_sd_has(num); objc_release_(data);
  uint64_t t0 = sceKernelGetProcessTimeWide(); TcHeader H; uint8_t *px, *b = tc_load_sheet(num, sd, &H, &px);
  if (!b && sd) { sd = 0; b = tc_load_sheet(num, 0, &H, &px); }
  uint64_t t1 = sceKernelGetProcessTimeWide(); if (!b) return self;
  uint32_t tex = gfx_tex_from_cache(&H, px, num, sd); free(b);
  uint8_t *o = (uint8_t *)self;
  *(uint32_t *)(o + *(int32_t *)(g_base + g_vm_id - g_vmbase)) = tex;
  *(uint32_t *)(o + *(int32_t *)(g_base + g_vm_w - g_vmbase)) = H.w; *(uint32_t *)(o + *(int32_t *)(g_base + g_vm_h - g_vmbase)) = H.h;
  g_vram += H.size; g_count++;
  static const char *kn[] = {"?", "half 16-bit", "16-bit", "palette", "DXT1"};
  dslogv("[bandwidth-bound: memory card] sheet data%04d%s: %s, %u KiB, read %.0f ms, upload %.0f ms (%u loads so far)", num, sd ? " (SD)" : "", kn[H.kind < 5 ? H.kind : 0], (unsigned)(H.size >> 10),
         (t1 - t0) / 1000.0, (sceKernelGetProcessTimeWide() - t1) / 1000.0, (unsigned)g_count);
  return self;
}
void tc_hooks(void) {
  Class_t *F = objc_getClass("filemanager"), *T = objc_getClass("Texture2D");
  if (!F || !T) { dslog("[error] graphics: filemanager / Texture2D not found, converted sheets not used"); return; }
  g_vm_id = 0x3b4dc4; g_vm_w = 0x3b4dc8; g_vm_h = 0x3b4dcc;   // offsets of _textureID, _width, _height
  g_ld_orig = class_lookup(F->isa, sel_registerName("_FileManagerLoadData:")); g_iw_orig = class_lookup(T, sel_registerName("initWithData:"));
  if (!g_ld_orig || !g_iw_orig || !g_ready) { dslog("[error] graphics: converted sheets not used (%d %d %d)", g_ld_orig != NULL, g_iw_orig != NULL, g_ready); return; }
  class_add_meta(F, "_FileManagerLoadData:", h_loadData); class_add(T, "initWithData:", h_initWithData);
  dslog("[OK] graphics: the game loads the converted sheets");
}
#endif
