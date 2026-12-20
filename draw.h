/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
draw - APSys 00.05 */
#ifndef DRAW_H
#define DRAW_H

#include "gui.h"

#define DRAW_ACT_NONE  0
#define DRAW_ACT_QUIT  1

#define TOOL_PENCIL    0
#define TOOL_BRUSH_S   1
#define TOOL_BRUSH_M   2
#define TOOL_BRUSH_L   3
#define TOOL_ERASER    4
#define TOOL_FILL      5
#define TOOL_COUNT     6

#define CANVAS_W  256
#define CANVAS_H  192

#define PALETTE_COLS 4
#define PALETTE_ROWS 4
#define PALETTE_COUNT (PALETTE_COLS * PALETTE_ROWS)

typedef struct {
    int tool;
    int color_r, color_g, color_b;
    int bg_r, bg_g, bg_b;
    int drawing;
    int last_x, last_y;
    int canvas_w, canvas_h;
    unsigned char canvas[CANVAS_W * CANVAS_H * 3];
    int canvas_ox, canvas_oy, canvas_lw, canvas_lh;
    float canvas_scale;
    int palette_r[PALETTE_COUNT];
    int palette_g[PALETTE_COUNT];
    int palette_b[PALETTE_COUNT];
} draw_t;

void draw_init(draw_t *D);
void draw_draw(draw_t *D, gui_gfx_t *g, int cx, int cy, int cw, int ch);
int  draw_press(draw_t *D, int cx, int cy, int cw, int ch, int vx, int vy);
void draw_drag_begin(draw_t *D, int lx, int ly);
void draw_drag_to(draw_t *D, int lx, int ly);
int  draw_key(draw_t *D, int key);

#endif
