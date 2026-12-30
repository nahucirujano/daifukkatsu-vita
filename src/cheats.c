// Cheats of the test builds, to go through the second loop in one run (user, 1.0). In the release this file has nothing.
//  - NO DAMAGE: FighterCollision (0x4153c) asks for the time of invincibility left before it takes a hit. Only that question gets a "yes":
//    the ship is not really invincible, because the last boss has a shield while it is.
//  - 2ND LOOP: at the end of Stage 5 of the first loop the game asks each player for the conditions (Info2SyuumeJyoukenAlivePlayer, 0x27ab8)
//    and keeps the answer in _g_Comp + 0x2d8: 0 no second loop, 1 Omote, 2 Ura. The answer is changed there; the game does the rest.
//  - START AT 1-5: SelectMain prepares the first stage of the run as GMStageClear(manager, stage, 1). The same as Arcade Practice does.
#include <string.h>
#include "ds.h"
#if PORT_RELEASE
int cheat_stage(void) { return 0; }
void cheat_patch_code(int (*hook)(uint32_t, uint32_t, void *)) { (void)hook; }
#else
#define IMPL __attribute__((pcs("aapcs")))
#define G32(a) (*(volatile int32_t *)G(a))
#define G16(a) (*(volatile int16_t *)G(a))
#define A_COMP     0x53f170   // _g_Comp
#define A_PRACTICE 0x40ccea   // _g_PracticeMode
#define A_STSTAGE  0x651c82   // _g_StartStage: the first stage of the run
static int g_c[3];            // no damage; 2nd loop: 0 the game's conditions, 1 Omote, 2 Ura; start: 0 at 1-1, 1 at 1-5
static const char *const g_v[3][3] = {{"OFF", "ON", "ON"}, {"NORMAL", "OMOTE", "URA"}, {"1-1", "1-5", "1-5"}};
int cheat_get(int i) { return g_c[i]; }
const char *cheat_value(int i) { return g_v[i][g_c[i]]; }
void cheat_next(int i) { g_c[i] = (g_c[i] + 1) % (i == 1 ? 3 : 2); dslog("test: no damage %s, 2nd loop %s, start at %s", cheat_value(0), cheat_value(1), cheat_value(2)); }
int cheat_stage(void) { return g_c[2] ? 4 : 0; }
__attribute__((used)) uint32_t cheat_hit_c(uint32_t player) {
  uint32_t t = ((IMPL uint32_t (*)(uint32_t))G(0x61ca0))(player); return t ? t : g_c[0] ? 1 : 0;
}
__attribute__((used)) uint32_t cheat_loop_c(uint32_t man, uint32_t fn, uint32_t arg) {
  uint32_t r = ((IMPL uint32_t (*)(uint32_t, uint32_t, uint32_t))G(0x5a000))(man, fn, arg); int own = G32(A_COMP + 0x2d8);
  if (g_c[1]) G32(A_COMP + 0x2d8) = g_c[1];
  dslog("test: end of the first loop, 2nd loop by the game's conditions %d (0 none, 1 Omote, 2 Ura), used %d", own, (int)G32(A_COMP + 0x2d8)); return r;
}
__attribute__((used)) uint32_t cheat_start_c(uint32_t man, uint32_t stage, uint32_t c) {
  if (g_c[2] && !G16(A_PRACTICE)) { stage = 4; G16(A_STSTAGE) = 4; dslog("test: the run begins at Stage 5"); }
  return ((IMPL uint32_t (*)(uint32_t, uint32_t, uint32_t))G(0x5a4dc))(man, stage, c);
}
#define THUNK(name, fn) ".global " name "\n .type " name ", %function\n " name ":\n  push {r4, lr}\n  mov r4, sp\n  bic sp, sp, #7\n  ldr r12, =" fn "\n  blx r12\n  mov sp, r4\n  pop {r4, pc}\n .ltorg\n"
__asm__(".arm\n .align 2\n" THUNK("cheat_th_hit", "cheat_hit_c") THUNK("cheat_th_loop", "cheat_loop_c") THUNK("cheat_th_start", "cheat_start_c") ".thumb\n");
void cheat_th_hit(void), cheat_th_loop(void), cheat_th_start(void);
void cheat_patch_code(int (*hook)(uint32_t, uint32_t, void *)) {
  int a = hook(0x41648, 0x61ca0, cheat_th_hit), b = hook(0x28f1c, 0x5a000, cheat_th_loop), c = hook(0xec370, 0x5a4dc, cheat_th_start);
  dslog("test: cheats in Options: no damage %s, 2nd loop %s, start %s", a ? "ready" : "OFF", b ? "ready" : "OFF", c ? "ready" : "OFF");
}
#endif
