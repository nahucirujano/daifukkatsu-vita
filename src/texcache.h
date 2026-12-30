#pragma once
#include <stdint.h>
#define TC_VERSION 1
enum { TC_HALF = 1, TC_FULL, TC_P8, TC_DXT1 };
typedef struct { char magic[4]; uint32_t version, kind, w, h, tw, th, size, pad[8]; } TcHeader;   // 64 bytes, then the data
int tc_kind_for(int num);
// GRAPHICS: SD. res/sdmap.bin says where each picture of an HD sheet is in the sheets of the SD version (no pictures in it).
typedef struct { char magic[4]; uint16_t version, sheets, files, pad; } SdMapHeader;    // then files x u16 (numbers of the SD data*.bin), then the sheets
typedef struct { uint16_t num, rects; uint32_t first; } SdMapSheet;                     // then all the rectangles
typedef struct { uint16_t x, y, w, h; uint32_t src; } SdMapRect;                        // in pixels of the 1024x1024 sheet; src: x | y << 10 | file << 20
uint16_t *tc_decode(uint8_t *file, uint32_t n, int *w, int *h);                         // rows from the top, 0x8000 = opaque
uint32_t tc_build_sd(uint16_t *hd, int w, int h, const SdMapRect *r, int nr, uint16_t *(*sheet)(void *, int, int *, int *), void *arg, uint8_t **out);
void tc_sheet_path(int num, int sd, char *p, int n);   // its file on the memory card
int tc_sd_ready(void);            // the SD sheets are on the memory card
int tc_sd_has(int num);           // this sheet has an SD one
uint8_t *tc_load_sheet(int num, int sd, TcHeader *h, uint8_t **data);   // the whole file (to free), or NULL
uint32_t tc_convert(uint8_t *file, uint32_t n, int kind, uint8_t **out, void (*lock)(int));
