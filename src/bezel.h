#pragma once
#include <stdint.h>
enum { BZ_RESURRECTION, BZ_REIGNITE1, BZ_REIGNITE2, BZ_MANUAL, BZ_STYLES };
// Numbers of the pictures: 0 none, 1-15 the five stages in the three styles, the two last bosses, 16 of the user, 7 of the menus, the vertical one
#define BZ_USERS 16
#define BZ_MENUS 7
enum { BZ_OFF, BZ_STAGE1, BZ_TAISA = 16, BZ_HIBA, BZ_USER1, BZ_MENU1 = BZ_USER1 + BZ_USERS, BZ_VERT = BZ_MENU1 + BZ_MENUS, BZ_COUNT };
#define BZ_SIDE 300      // columns kept of each side
#define BZ_BAND 72       // lines kept of each band of the vertical one
extern int g_bz_style, g_bz_manual, g_bz_menu;
const char *bz_style_id(int s);
int bz_id(int k, char *b, int n), bz_file(int k, char *b, int n);
void bz_set_have(int k, int have); int bz_have(int k);
int bz_option(const char *key, const char *v), bz_options_write(char *b, int n);
void bz_boss(int k, int stage), bz_state(int m, int stage);
int bz_play(void), bz_menu(void);
void bz_next(int in_play, char *text, int n);
void bz_size(int k, int *w, int *h);
uint8_t *bz_pack(int k, const uint8_t *px, int w, int h);   // malloc
