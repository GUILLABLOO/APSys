/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
ms - APSys 00.05 */

#ifndef MS_H
#define MS_H

#include "gui.h"

#define MS_ACT_QUIT   1
#define MS_ACT_NONE   0

#define MS_MAX_NOTES  256
#define MS_MAX_TIME   330

typedef struct {
    int freq_hz;
    float duration;
} ms_note_t;

typedef struct {
    ms_note_t notes[MS_MAX_NOTES];
    int note_count;
    int current_note;
    float play_time;
    int playing;
    int selected;
    ms_note_t undo_stack[MS_MAX_NOTES];
    int undo_count;
    ms_note_t redo_stack[MS_MAX_NOTES];
    int redo_count;
    float viz_bars[32];
    int file_vol;
    char file_path[96];
    char file_name[32];
    int file_loaded;
    int scroll_y;
    char input_buf[64];
    int input_mode;
} ms_t;

void ms_init(ms_t *M);
void ms_draw(ms_t *M, gui_gfx_t *g, int cx, int cy, int cw, int ch);
int  ms_key(ms_t *M, int key, int ctrl);
void ms_tick(ms_t *M);
int  ms_load(ms_t *M, int vol, const char *path, const char *name);
int  ms_save(ms_t *M);

#endif
