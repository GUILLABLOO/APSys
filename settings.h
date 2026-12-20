/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
settings - APSys 00.05 */
#ifndef SETTINGS_H
#define SETTINGS_H

#include "gui.h"

#define SET_ACT_NONE 0
#define SET_ACT_QUIT 1

#define TASKBAR_BOTTOM     0
#define TASKBAR_TOP        1

#define WALLPAPER_CHECKER  0
#define WALLPAPER_GRADIENT 1
#define WALLPAPER_STRIPES  2
#define WALLPAPER_STARS    3
#define WALLPAPER_SOLID    4
#define WALLPAPER_CUBE3D   5
#define WALLPAPER_DIAG     6
#define WALLPAPER_MAX      7

typedef struct {
    int wp;
    int clock_mode;
    int taskbar_pos;
    int sel;
    int page_sel;
    char status[48];
} settings_t;

const settings_t* settings_cfg(void);
void settings_load_cfg(void);
void settings_save_cfg(void);
void settings_init(settings_t *S);
void settings_draw(settings_t *S, gui_gfx_t *g, int cx, int cy, int cw, int ch);
int  settings_hit(settings_t *S, int cx, int cy, int cw, int ch, int vx, int vy);
void settings_press(settings_t *S, int idx);
int  settings_key(settings_t *S, int key, int ctrl);
void settings_wallpaper(gui_gfx_t *g);
int  settings_panel_clock_width(void);
void settings_draw_panel_clock(gui_gfx_t *g, int x, int y, int h);

#endif
