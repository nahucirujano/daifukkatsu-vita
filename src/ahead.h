#pragma once
#include <stdint.h>
enum { AHEAD_FILE, AHEAD_HD, AHEAD_SD };   // dataNNNN.bin of the game, converted sheet, SD sheet
uint8_t *ahead_take(int num, int kind, uint32_t *n);
void ahead_hold(int d);
void ahead_tick(int state, int stage, int route, int next_route, int practice, int arranged, int sd);
