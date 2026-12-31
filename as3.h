/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2027 GUILLABLOO
as3 - APSys 00.07 */
#ifndef AS3_H
#define AS3_H

#include "gui.h"

typedef unsigned char u8;
typedef float f32;

#define AS3_MAX_OBJECTS 64
#define AS3_TYPE_CUBE   0
#define AS3_TYPE_SPHERE 1
#define AS3_TYPE_CONE   2

typedef struct {
    int type;       
    f32 x, y, z;    
    f32 sx, sy, sz; 
    f32 rx, ry, rz; 
    u8 r, g, b;     
    u8 a_fill;      
    u8 cr, cg, cb;  
    u8 a_cont;      
} as3_obj_t;

typedef enum {
    AS3_MODE_SELECT = 0,
    AS3_MODE_MOVE,
    AS3_MODE_SCALE,
    AS3_MODE_ROTATE
} as3_mode_t;

typedef struct {
    as3_obj_t objects[AS3_MAX_OBJECTS];
    int count;
    int selected;   
    
    f32 cam_yaw, cam_pitch, cam_dist;
    
    as3_mode_t mode;
    int dragging;
    int drag_axis;  
    f32 drag_start_val;
    int mouse_x_prev, mouse_y_prev;
    
    int vp_w, vp_h; 
    int sb_x, sb_y, sb_w, sb_h; 
    
    int outliner_scroll;
    
    int color_input_active;
    char color_buf[16];
    int color_cursor;       
    
    int active_axis; 

} as3_ctx_t;

void as3_init(as3_ctx_t *C);
void as3_tick(as3_ctx_t *C);
void as3_draw(as3_ctx_t *C, gui_gfx_t *g, int cx, int cy, int cw, int ch);
int  as3_click(as3_ctx_t *C, int mx, int my); 
int  as3_release(as3_ctx_t *C);               
int  as3_key(as3_ctx_t *C, int key, int ctrl, int shift); 
int  as3_save(as3_ctx_t *C, char *buf, int max_len); 
int  as3_load(as3_ctx_t *C, const char *text, int len); 

#endif
