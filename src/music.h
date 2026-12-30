#pragma once
#include <stdint.h>
enum { MUS_GAME, MUS_ARCADE, MUS_BL, MUS_BLARR, MUS_REIGNITE, MUS_SETS };
int mus_have(int set);                       // its files are on the memory card
int mus_source(uint32_t al_name, int *intro);// tune of the "Arcade" music that an OpenAL source plays (-1: another sound), intro = its first part
int mus_started(int tune, int intro);        // the game begins to play it; returns the tune to put instead
int mus_ready(int set, int tune);            // the other version of the tune can be heard
void mus_block(int set, int tune, int fresh, int32_t *acc, int n, int gain);   // mixer: n stereo frames at 48 kHz, gain of 256
int mus_tail(int set, int32_t *acc, int n); // mixer: no such music in this block; the tune goes on for a moment
void mus_poll(int set);                      // mixer, each block: the choice of the Options menu
