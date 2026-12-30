#pragma once
#include "sprite_core.h"
typedef struct { uint32_t tex; uint8_t blend, solid; uint16_t first, count; } SprBatch;   // first, count: sprites; solid: nothing to blend in the run
// gl.c
uint32_t gfx_cur_fb(void), gfx_play_tex(void);   // gfx_play_tex: the picture of the play, 480x640 (0 = the game's own 1024x1024)
int gfx_tex_sheet(uint32_t tex);         // number of its data*.bin when it is an HD sheet of the cache, or -1
int gfx_sd_view(void);   // the play is drawn at 240x320 (GRAPHICS: SD)
void gfx_play_rect(int x0, int y0, int x1, int y1);   // where the game puts it in its screen
void gfx_sprites_target(uint32_t fb, int w, int h);
void gfx_sprites_draw(const SprV *v, int nq, const SprBatch *b, int nb);
// sprites.c
int arm_jump(uint32_t vm, uint32_t expect, void *target);
void sprites_patch_code(void);
void sprites_hooks(void);
