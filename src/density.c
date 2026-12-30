// DENSITY: how many bullets of the enemies there can be at the same time. The iPhone versions make no more when there are 500 (Shot2,
// 0x1ec58): in the densest attacks a part of the pattern never comes out. The arcade version 1.5, as the PC release has it, allows
// 1,500. With the option, the same here. (The other limits are already the same in both: 250 new bullets in a step, 3,000 groups of
// collision.)
// The game keeps its bullets in an array of 500 and hands them out by a ring of 500 pointers. The ring is replaced by one of 1,504 (a
// number that fits in the "cmp" of the game's code), with the 500 of the game first and 1,004 more kept here; and the limit, a variable
// of the game, is written before each step. The option is chosen in the menus, never during a run (overlay.c), it is only for Arcade Mode,
// and the records tell one from the other (records.c).
#include <string.h>
#include "ds.h"
#define IMPL __attribute__((pcs("aapcs")))
#define BUL_SIZE 0x140
#define BUL_GAME 500
#define BUL_RING 1504
#define A_BULWORK 0x855fbc             // g_lpBulWork; at +0x2710c, the limit
#define A_ADDRLIST 0x855fc4            // g_addrlist: 500 pointers
static uint32_t g_ring[BUL_RING];
static uint8_t g_more[(BUL_RING - BUL_GAME) * BUL_SIZE] __attribute__((aligned(16)));
static int g_ok; __attribute__((used)) uintptr_t bul_o_init;
extern int ov_density(void);

// BulletInit(manager): the game clears its bullets and fills its ring; then ours.
__attribute__((used)) void bul_init_c(uint32_t man) {
  ((IMPL void (*)(uint32_t))bul_o_init)(man);
  memset(g_more, 0, sizeof g_more);
  memcpy(g_ring, (const void *)G(A_ADDRLIST), BUL_GAME * 4);
  for (int i = 0; i < BUL_RING - BUL_GAME; i++) { uint8_t *b = g_more + i * BUL_SIZE; *(uint32_t *)(b + 0xc8) = man; g_ring[BUL_GAME + i] = (uint32_t)(uintptr_t)b; }
}
extern void bul_th_init(void);
__asm__(".arm\n .balign 4\n .global bul_th_init\n .type bul_th_init, %function\n bul_th_init:\n  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n  ldr r12, =bul_init_c\n  blx r12\n  mov sp, r4\n  pop {r4, pc}\n .ltorg\n .thumb\n");

// Only in Arcade Mode (user): Smartphone Mode exists only on the iPhone, and 500 is what it was made with.
#define A_GAMEMODE 0x40cccc            // 0 Smartphone, 1 Arcade
int bul_limit(void) { return g_ok && ov_density() && *(volatile int32_t *)G(A_GAMEMODE) == 1 ? 1500 : BUL_GAME; }
void bul_step(void) {                  // before each step of the game
  uint32_t w = *(volatile uint32_t *)G(A_BULWORK); if (g_ok && w) *(volatile uint32_t *)(uintptr_t)(w + 0x2710c) = (uint32_t)bul_limit();
}
void bul_patch_code(int (*hook_bl)(uint32_t, uint32_t, void *)) {   // from pad_patch_code: before the caches are flushed
  // Shot2 takes from the ring, BulletEnd gives back: the address (relative to the "add r, pc, r") and the size
  static const struct { uint32_t add, lit, cmp; } at[2] = {{0x1ed60, 0x1f094, 0x1ed70}, {0x1f0d0, 0x1f140, 0x1f0e4}};
  int ok = 1;
  for (int i = 0; i < 2; i++) ok &= *(uint32_t *)G(at[i].cmp) == 0xe3530f7d && at[i].add + 8 + *(uint32_t *)G(at[i].lit) == A_ADDRLIST;
  bul_o_init = (uintptr_t)G(0x1e9dc);
  if (ok) ok = hook_bl(0x3973c, 0x1e9dc, bul_th_init);
  if (ok) for (int i = 0; i < 2; i++) {
    *(uint32_t *)G(at[i].lit) = (uint32_t)(uintptr_t)g_ring - ((uint32_t)(uintptr_t)G(at[i].add) + 8);
    *(uint32_t *)G(at[i].cmp) = 0xe3530e5e;                            // cmp r3, #1504
  }
  g_ok = ok;
  dslog("%sdensity: up to 1,500 bullets at the same time, as in the arcade, %s; now %d", ok ? "" : "[warning] ", ok ? "ready" : "OFF: unexpected code", bul_limit());
}
