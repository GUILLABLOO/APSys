/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2027 GUILLABLOO
cs - APSys 00.07 Christmas Edition */
#ifndef CS_H
#define CS_H

#include "gui.h"

typedef struct {
    int frame;
    int music_timer;
} cs_t;

void cs_init(cs_t *C);
void cs_tick(cs_t *C);
void cs_draw(cs_t *C, gui_gfx_t *g, int cx, int cy, int cw, int ch);
int  cs_key(cs_t *C, int key, int ctrl);

#endif
