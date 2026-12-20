/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
draw - APSys 00.05
РИСОВАЛОЧКАААААААААААААААА :D, маленькая */
#include "draw.h"
#include "key.h"

typedef unsigned char u8;
typedef unsigned int  u32;

#define FILL_STACK  4096
#define PANEL_W     72
#define CANVAS_OX   80
#define CANVAS_OY   8

static const char *tool_names[TOOL_COUNT] = {
    "PENCIL", "BRUSH-S", "BRUSH-M", "BRUSH-L", "ERASER", "FILL"
};

static const char *tool_keys = "123456";

static const int default_palette[PALETTE_COUNT][3] = {
    {  0,   0,   0}, {128, 128, 128}, {255,   0,   0}, {255, 128,   0},
    {255, 255,   0}, {  0, 255,   0}, {  0, 255, 255}, {  0,   0, 255},
    {128,   0, 255}, {255,   0, 255}, {255, 200, 200}, {200, 255, 200},
    {200, 200, 255}, {255, 255, 255}, {180, 100,  50}, { 80,  50,  20},
};

void draw_init(draw_t *D) {
    D->tool = TOOL_PENCIL;
    D->color_r = 0; D->color_g = 0; D->color_b = 0;
    D->bg_r = 255; D->bg_g = 255; D->bg_b = 255;
    D->drawing = 0;
    D->last_x = -1; D->last_y = -1;
    D->canvas_w = CANVAS_W;
    D->canvas_h = CANVAS_H;
    D->canvas_ox = 0; D->canvas_oy = 0;
    D->canvas_lw = 0; D->canvas_lh = 0;
    D->canvas_scale = 1.0f;
    for (int i = 0; i < PALETTE_COUNT; i++) {
        D->palette_r[i] = default_palette[i][0];
        D->palette_g[i] = default_palette[i][1];
        D->palette_b[i] = default_palette[i][2];
    }
    u8 *p = D->canvas;
    for (int i = 0; i < CANVAS_W * CANVAS_H; i++) {
        *p++ = 255; *p++ = 255; *p++ = 255;
    }
}

static void canvas_set(draw_t *D, int x, int y, u8 r, u8 g, u8 b) {
    if (x < 0 || x >= D->canvas_w || y < 0 || y >= D->canvas_h) return;
    int off = (y * D->canvas_w + x) * 3;
    D->canvas[off] = r;
    D->canvas[off + 1] = g;
    D->canvas[off + 2] = b;
}

static void canvas_get(draw_t *D, int x, int y, u8 *r, u8 *g, u8 *b) {
    if (x < 0 || x >= D->canvas_w || y < 0 || y >= D->canvas_h) {
        *r = (u8)D->bg_r; *g = (u8)D->bg_g; *b = (u8)D->bg_b;
        return;
    }
    int off = (y * D->canvas_w + x) * 3;
    *r = D->canvas[off]; *g = D->canvas[off+1]; *b = D->canvas[off+2];
}

static int color_eq(u8 r1, u8 g1, u8 b1, u8 r2, u8 g2, u8 b2) {
    return r1==r2 && g1==g2 && b1==b2;
}

static void flood_fill(draw_t *D, int sx, int sy, u8 fr, u8 fg, u8 fb, u8 tr, u8 tg, u8 tb) {
    if (color_eq(fr, fg, fb, tr, tg, tb)) return;
    if (sx < 0 || sx >= D->canvas_w || sy < 0 || sy >= D->canvas_h) return;

    int stack[FILL_STACK];
    int sp = 0;
    stack[sp++] = sy * D->canvas_w + sx;

    while (sp > 0) {
        int pos = stack[--sp];
        int x = pos % D->canvas_w;
        int y = pos / D->canvas_w;

        u8 cr, cg, cb;
        canvas_get(D, x, y, &cr, &cg, &cb);
        if (!color_eq(cr, cg, cb, fr, fg, fb)) continue;

        canvas_set(D, x, y, tr, tg, tb);

        if (x > 0 && sp < FILL_STACK - 1) stack[sp++] = pos - 1;
        if (x < D->canvas_w - 1 && sp < FILL_STACK - 1) stack[sp++] = pos + 1;
        if (y > 0 && sp < FILL_STACK - 1) stack[sp++] = pos - D->canvas_w;
        if (y < D->canvas_h - 1 && sp < FILL_STACK - 1) stack[sp++] = pos + D->canvas_w;
    }
}

static int brush_radius(int tool) {
    switch (tool) {
        case TOOL_PENCIL:  return 0;
        case TOOL_BRUSH_S: return 1;
        case TOOL_BRUSH_M: return 3;
        case TOOL_BRUSH_L: return 6;
        case TOOL_ERASER:  return 3;
        default: return 0;
    }
}

static void paint_pixel(draw_t *D, int x, int y) {
    int r = brush_radius(D->tool);
    u8 cr, cg, cb;
    if (D->tool == TOOL_ERASER) {
        cr = (u8)D->bg_r; cg = (u8)D->bg_g; cb = (u8)D->bg_b;
    } else {
        cr = (u8)D->color_r; cg = (u8)D->color_g; cb = (u8)D->color_b;
    }
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (r > 0 && dx*dx + dy*dy > r*r) continue;
            canvas_set(D, x + dx, y + dy, cr, cg, cb);
        }
    }
}

static void paint_line(draw_t *D, int x0, int y0, int x1, int y1) {
    int dx = x1 - x0, dy = y1 - y0;
    int ax = dx > 0 ? dx : -dx;
    int ay = dy > 0 ? dy : -dy;
    int sx = dx > 0 ? 1 : -1;
    int sy = dy > 0 ? 1 : -1;
    int err = ax - ay;
    int x = x0, y = y0;
    for (;;) {
        paint_pixel(D, x, y);
        if (x == x1 && y == y1) break;
        int e2 = 2 * err;
        if (e2 > -ay) { err -= ay; x += sx; }
        if (e2 < ax)  { err += ax; y += sy; }
    }
}

static int screen_to_canvas(draw_t *D, int lx, int ly, int *cx, int *cy) {
    int ox = D->canvas_ox;
    int oy = D->canvas_oy;
    int lw = D->canvas_lw;
    int lh = D->canvas_lh;
    if (lw <= 0 || lh <= 0) return 0;

    float scale = D->canvas_scale;
    int ox2 = ox + (lw - (int)((float)D->canvas_w * scale)) / 2;
    int oy2 = oy + (lh - (int)((float)D->canvas_h * scale)) / 2;

    int lx2 = (int)((float)(lx - ox2) / scale);
    int ly2 = (int)((float)(ly - oy2) / scale);

    if (lx2 < 0 || lx2 >= D->canvas_w || ly2 < 0 || ly2 >= D->canvas_h) return 0;
    *cx = lx2;
    *cy = ly2;
    return 1;
}

static int hit_tool_button(int lx, int ly) {
    for (int i = 0; i < TOOL_COUNT; i++) {
        int by = CANVAS_OY + i * 22;
        if (lx >= 4 && lx < PANEL_W - 4 && ly >= by && ly < by + 20) {
            return i;
        }
    }
    return -1;
}

static int hit_palette(draw_t *D, int lx, int ly) {
    int py0 = CANVAS_OY + TOOL_COUNT * 22 + 12;
    int cell = 14;
    int gap = 2;
    int total_w = PALETTE_COLS * cell + (PALETTE_COLS - 1) * gap;
    int total_h = PALETTE_ROWS * cell + (PALETTE_ROWS - 1) * gap;
    int px0 = 4 + (PANEL_W - 8 - total_w) / 2;

    if (lx < px0 || lx >= px0 + total_w) return -1;
    if (ly < py0 || ly >= py0 + total_h) return -1;

    int col = (lx - px0) / (cell + gap);
    int row = (ly - py0) / (cell + gap);
    if (col < 0 || col >= PALETTE_COLS) return -1;
    if (row < 0 || row >= PALETTE_ROWS) return -1;
    return row * PALETTE_COLS + col;
}

int draw_press(draw_t *D, int cx, int cy, int cw, int ch, int vx, int vy) {
    int lx = vx - cx;
    int ly = vy - cy;
    int tool = hit_tool_button(lx, ly);
    if (tool >= 0) {
        D->tool = tool;
        return 0;
    }

    int pal = hit_palette(D, lx, ly);
    if (pal >= 0) {
        D->color_r = D->palette_r[pal];
        D->color_g = D->palette_g[pal];
        D->color_b = D->palette_b[pal];
        return 0;
    }

    int lw = cw - CANVAS_OX - 8;
    int lh = ch - CANVAS_OY - 8;
    if (lw < 64) lw = 64;
    if (lh < 64) lh = 64;
    D->canvas_ox = CANVAS_OX;
    D->canvas_oy = CANVAS_OY;
    D->canvas_lw = lw;
    D->canvas_lh = lh;
    float sx = (float)lw / (float)D->canvas_w;
    float sy = (float)lh / (float)D->canvas_h;
    D->canvas_scale = sx < sy ? sx : sy;

    int hx, hy;
    if (!screen_to_canvas(D, lx, ly, &hx, &hy)) return 0;

    if (D->tool == TOOL_FILL) {
        u8 fr, fg, fb;
        canvas_get(D, hx, hy, &fr, &fg, &fb);
        u8 tr = (u8)D->color_r, tg = (u8)D->color_g, tb = (u8)D->color_b;
        flood_fill(D, hx, hy, fr, fg, fb, tr, tg, tb);
        return 1;
    }

    paint_pixel(D, hx, hy);
    D->last_x = hx;
    D->last_y = hy;
    D->drawing = 1;
    return 1;
}

void draw_drag_begin(draw_t *D, int lx, int ly) {
    int hx, hy;
    if (screen_to_canvas(D, lx, ly, &hx, &hy)) {
        D->last_x = hx;
        D->last_y = hy;
        D->drawing = 1;
    }
}

void draw_drag_to(draw_t *D, int lx, int ly) {
    if (!D->drawing) return;
    int hx, hy;
    if (!screen_to_canvas(D, lx, ly, &hx, &hy)) return;

    if (D->last_x < 0) {
        paint_pixel(D, hx, hy);
    } else {
        paint_line(D, D->last_x, D->last_y, hx, hy);
    }
    D->last_x = hx;
    D->last_y = hy;
}

void draw_draw(draw_t *D, gui_gfx_t *g, int cx, int cy, int cw, int ch) {
    int lw = cw - CANVAS_OX - 8;
    int lh = ch - CANVAS_OY - 8;
    if (lw < 64) lw = 64;
    if (lh < 64) lh = 64;
    D->canvas_ox = CANVAS_OX;
    D->canvas_oy = CANVAS_OY;
    D->canvas_lw = lw;
    D->canvas_lh = lh;
    float sx = (float)lw / (float)D->canvas_w;
    float sy = (float)lh / (float)D->canvas_h;
    D->canvas_scale = sx < sy ? sx : sy;
    g->rect(cx, cy, cw, ch, 40, 42, 50);
    int pw = PANEL_W;
    if (pw > cw - 20) pw = cw - 20;
    g->rect(cx, cy, pw, ch, 30, 32, 40);
    for (int i = 0; i < TOOL_COUNT; i++) {
        int by = cy + CANVAS_OY + i * 22;
        if (by + 20 > cy + ch - 100) break;
        if (i == D->tool) {
            g->rect(cx + 4, by, pw - 8, 20, 80, 80, 100);
            g->str(tool_names[i], cx + 8, by + 4, 255, 255, 255);
        } else {
            g->rect(cx + 4, by, pw - 8, 20, 50, 50, 60);
            g->str(tool_names[i], cx + 8, by + 4, 180, 180, 180);
        }
    }

    int py0 = cy + CANVAS_OY + TOOL_COUNT * 22 + 12;
    int cell = 14;
    int gap = 2;
    int total_w = PALETTE_COLS * cell + (PALETTE_COLS - 1) * gap;
    int px0 = cx + 4 + (pw - 8 - total_w) / 2;
    if (py0 + PALETTE_ROWS * cell + (PALETTE_ROWS - 1) * gap < cy + ch - 50) {
        g->str("COLOR", cx + 8, py0 - 10, 180, 180, 180);
        for (int i = 0; i < PALETTE_COUNT; i++) {
            int row = i / PALETTE_COLS;
            int col = i % PALETTE_COLS;
            int bx = px0 + col * (cell + gap);
            int by = py0 + row * (cell + gap);
            int is_sel = (D->color_r == D->palette_r[i] &&
                          D->color_g == D->palette_g[i] &&
                          D->color_b == D->palette_b[i]);
            if (is_sel) {
                g->rect(bx - 1, by - 1, cell + 2, cell + 2, 255, 255, 255);
            }
            g->rect(bx, by, cell, cell,
                    (u8)D->palette_r[i], (u8)D->palette_g[i], (u8)D->palette_b[i]);
        }
    }

    int cy2 = cy + ch - 40;
    if (cy2 > py0 + PALETTE_ROWS * (cell + gap) + 10) {
        g->rect(cx + 4, cy2, pw - 8, 16,
                (u8)D->color_r, (u8)D->color_g, (u8)D->color_b);
        g->str("1-6:TOOLS  ESC:EXIT", cx + 4, cy + ch - 14, 150, 150, 150);
    }

    int ox = cx + CANVAS_OX;
    int oy = cy + CANVAS_OY;
    float scale = D->canvas_scale;
    int ox2 = ox + (lw - (int)((float)D->canvas_w * scale)) / 2;
    int oy2 = oy + (lh - (int)((float)D->canvas_h * scale)) / 2;
    int dw = (int)((float)D->canvas_w * scale);
    int dh = (int)((float)D->canvas_h * scale);
    g->rect(ox2, oy2, dw, dh, 255, 255, 255);
    for (int y = 0; y < D->canvas_h; y++) {
        for (int x = 0; x < D->canvas_w; x++) {
            u8 r, gr, b;
            canvas_get(D, x, y, &r, &gr, &b);
            if (r == 255 && gr == 255 && b == 255) continue;
            int px0 = ox2 + (int)((float)x * scale);
            int py0 = oy2 + (int)((float)y * scale);
            int px1 = ox2 + (int)((float)(x + 1) * scale);
            int py1 = oy2 + (int)((float)(y + 1) * scale);
            int rw = px1 - px0; if (rw < 1) rw = 1;
            int rh = py1 - py0; if (rh < 1) rh = 1;
            g->rect(px0, py0, rw, rh, r, gr, b);
        }
    }

    g->rect(ox2 - 1, oy2 - 1, dw + 2, 1, 100, 100, 100);
    g->rect(ox2 - 1, oy2 + dh, dw + 2, 1, 100, 100, 100);
    g->rect(ox2 - 1, oy2, 1, dh, 100, 100, 100);
    g->rect(ox2 + dw, oy2, 1, dh, 100, 100, 100);
    g->str("DRAW", cx + CANVAS_OX, cy + 8, 200, 200, 200);
}

int draw_key(draw_t *D, int key) {
    if (key == KEY_ESC) return DRAW_ACT_QUIT;

    for (int i = 0; i < TOOL_COUNT; i++) {
        if (key == tool_keys[i]) {
            D->tool = i;
            return DRAW_ACT_NONE;
        }
    }

    if (key == '+' || key == '=') {
        D->color_r = (D->color_r + 30) % 256;
        D->color_g = (D->color_g + 30) % 256;
        D->color_b = (D->color_b + 30) % 256;
    }
    if (key == '-' || key == '_') {
        D->color_r = (D->color_r + 226) % 256;
        D->color_g = (D->color_g + 226) % 256;
        D->color_b = (D->color_b + 226) % 256;
    }

    return DRAW_ACT_NONE;
}
