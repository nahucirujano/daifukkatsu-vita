#pragma once
// ---- Game being ported: DoDonPachi Resurrection HD 1.0.0 for iOS (CAVE; executable "ddprHD", armv7 slice, ARM code) ----
#define GAME_DIR      "ux0:data/daifukkatsu"
#define GAME_EXE      "ddprHD"
#define GAME_TITLE    "DoDonPachi Resurrection"
#define GAME_VERSION  "1.0.0"
#define GAME_BUNDLE   "jp.co.cave.ddpr2HD"
#define GAME_PACK     "data0000.bin"       // a file every copy of the game has (the game keeps one file per sheet / sound)
#define PORT_BUILD    "of 1.0"
#define FUTARI_ADDRS  0
#define GAME_DS       0      // 1 = Deathsmiles-only code
// Executable linked at a fixed address, without a rebase table: the addresses to move come from relocs.bin (rebuilt by
// comparing the armv6 and armv7 slices). The net for missed ones (main.c) is on, for addresses inside __DATA.
#define LOWFIX_ON     1
#define DATA_START    0x3a7000u
#define LOWFIX_MIN    0x3a7000u
#include <stdint.h>
extern uintptr_t g_base; extern uint32_t g_vmbase, g_vmsize;
void dslog(const char *fmt, ...);
void dslog_init(void);
void dslog_flush(void);
void dslog_clear(void);
// Inline caches of the game's message call sites (objc.c ic_entry): not installed yet (stage 2). The space before the image
// is kept small until then.
#define IC_BLOCK 24
#define PRE_AREA_BYTES 0x10000u
#define HOOK_AREA_OFF  0xf000u
#ifndef DS_VERBOSE
#define DS_VERBOSE 0   // test builds: 1; release: 0
#endif
#ifndef PORT_RELEASE
#define PORT_RELEASE 1   // test builds: 0; release: 1 (the test_* lines of options.txt are ignored)
#endif
#define dslogv(...) do { if (DS_VERBOSE) dslog(__VA_ARGS__); } while (0)
uintptr_t resolve_import(const char *name, int is_data);
void *dummy_data(const char *name);
int load_game(const char *path, uint32_t *main_addr);
#define GAMEADDR(p) ((unsigned)((uintptr_t)(p) - g_base + g_vmbase))
#define G(a) (g_base + (a) - g_vmbase)                  // address of the executable -> address in memory
#define G32(a) (*(volatile int32_t *)G(a))
#define SOFTFP __attribute__((pcs("aapcs")))
typedef struct { char name[16]; uint32_t addr, size; } GameSection;
extern GameSection g_sections[16]; extern uint32_t g_nsections;
const GameSection *game_section(const char *name);
int is_game_ret(uint32_t w);   // does w look like a return address into the game's __text? (ARM code: even addresses)
void objc_bridge_init(void);
void objc_load_image(void);
uintptr_t objc_resolve_symbol(const char *name);
// realign_call copies up to 96 bytes above sp: threads entering the game leave stack headroom
#define STACK_PAD() volatile char _stack_pad[256]; _stack_pad[0] = 0; _stack_pad[255] = _stack_pad[0]
