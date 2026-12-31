/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
cs - APSys 00.05 Christmas Edition */
/* ЁЁЁЁЁЁЁЁЁЁЁЁЁЁЁЁЛОЧКААААААААААААААААААААААААА */
#include "cs.h"
#include "key.h"

typedef unsigned char u8;

static float my_sin(float x) {
    const float PI = 3.14159265f;
    while (x > PI) x -= 2 * PI;
    while (x < -PI) x += 2 * PI;
    float x2 = x * x;
    return x - (x2 * x) / 6.0f + (x2 * x2 * x) / 120.0f;
}

static float my_sqrt(float v) {
    if (v <= 0.0f) return 0.0f;
    float x = v * 0.5f + 0.5f;
    for (int i = 0; i < 24; ++i) x = (x + v / x) * 0.5f;
    return x;
}

static const u8 PALETTE[5][3] = {
    {255, 140,   0},
    {220,  30,  30},
    { 30,  80, 220},
    {240,  80, 180},
    { 30, 220,  60}
};

static void lerp_color(const u8 a[3], const u8 b[3], float t, u8 out[3]) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    out[0] = (u8)(a[0] + (b[0] - a[0]) * t);
    out[1] = (u8)(a[1] + (b[1] - a[1]) * t);
    out[2] = (u8)(a[2] + (b[2] - a[2]) * t);
}

static void get_palette_color(float phase, u8 out[3]) {
    while (phase < 0.0f) phase += 1.0f;
    while (phase >= 1.0f) phase -= 1.0f;
    float scaled = phase * 5.0f;
    int idx = (int)scaled;
    float frac = scaled - (float)idx;
    int next = (idx + 1) % 5;
    lerp_color(PALETTE[idx], PALETTE[next], frac, out);
}

static void fill_triangle(gui_gfx_t *g, int x0, int y0, int x1, int y1, int x2, int y2,
                          u8 r, u8 gr, u8 b, int cx, int cy, int cw, int ch) {
    int xs[3] = {x0, x1, x2};
    int ys[3] = {y0, y1, y2};
    for (int i = 0; i < 2; i++) {
        for (int j = i + 1; j < 3; j++) {
            if (ys[i] > ys[j]) {
                int tmp = ys[i]; ys[i] = ys[j]; ys[j] = tmp;
                tmp = xs[i]; xs[i] = xs[j]; xs[j] = tmp;
            }
        }
    }
    int min_y = ys[0], max_y = ys[2];
    if (min_y < cy) min_y = cy;
    if (max_y >= cy + ch) max_y = cy + ch - 1;
    for (int y = min_y; y <= max_y; y++) {
        int intersections[2];
        int ni = 0;
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3;
            int y1p = ys[i], y2p = ys[j];
            int x1p = xs[i], x2p = xs[j];
            if ((y1p <= y && y2p > y) || (y2p <= y && y1p > y)) {
                int x = x1p + (y - y1p) * (x2p - x1p) / (y2p - y1p);
                if (ni < 2) intersections[ni++] = x;
            }
        }
        if (ni == 2) {
            if (intersections[0] > intersections[1]) {
                int t = intersections[0]; intersections[0] = intersections[1]; intersections[1] = t;
            }
            if (intersections[0] < cx) intersections[0] = cx;
            if (intersections[1] >= cx + cw) intersections[1] = cx + cw - 1;
            if (intersections[1] >= intersections[0]) {
                g->rect(intersections[0], y, intersections[1] - intersections[0] + 1, 1, r, gr, b);
            }
        }
    }
}

static void draw_ball(gui_gfx_t *g, int bx, int by, int r, u8 red, u8 green, u8 blue,
                      int cx, int cy, int cw, int ch) {
    for (int dy = -r; dy <= r; dy++) {
        int dx = (int)my_sqrt((float)(r * r - dy * dy));
        int py = by + dy;
        if (py < cy || py >= cy + ch) continue;
        int px_start = bx - dx;
        int px_end = bx + dx;
        if (px_start < cx) px_start = cx;
        if (px_end >= cx + cw) px_end = cx + cw - 1;
        if (px_end >= px_start) {
            g->rect(px_start, py, px_end - px_start + 1, 1, red, green, blue);
        }
    }
}

void cs_init(cs_t *C) {
    C->frame = 0;
    C->music_timer = 0;
}

void cs_tick(cs_t *C) {
    C->frame++;
}

int cs_key(cs_t *C, int key, int ctrl) {
    (void)C;
    if (key == KEY_ESC || (ctrl && (key == 'l' || key == 'L'))) return 1;
    return 0;
}

void cs_draw(cs_t *C, gui_gfx_t *g, int cx, int cy, int cw, int ch) {
    g->rect(cx, cy, cw, ch, 255, 255, 255);
    if (cw < 100 || ch < 120) return;

    int center_x = cx + cw / 2;
    int base_y = cy + ch - 40;

    int w1 = cw * 40 / 100; if (w1 > 120) w1 = 120;
    int w2 = cw * 32 / 100; if (w2 > 100) w2 = 100;
    int w3 = cw * 24 / 100; if (w3 > 80)  w3 = 80;
    int h1 = ch * 25 / 100;
    int h2 = ch * 25 / 100;
    int h3 = ch * 25 / 100;
    int y1 = base_y;
    int y2 = base_y - h1 + 10;
    int y3 = base_y - h1 - h2 + 20;

    fill_triangle(g, center_x, y1 - h1, center_x - w1/2, y1, center_x + w1/2, y1,
                  0, 120, 0, cx, cy, cw, ch);
    fill_triangle(g, center_x, y2 - h2, center_x - w2/2, y2, center_x + w2/2, y2,
                  0, 140, 0, cx, cy, cw, ch);
    fill_triangle(g, center_x, y3 - h3, center_x - w3/2, y3, center_x + w3/2, y3,
                  0, 160, 0, cx, cy, cw, ch);

    int tw = cw * 6 / 100; if (tw < 8) tw = 8;
    int th = ch * 8 / 100; if (th < 10) th = 10;
    g->rect(center_x - tw/2, base_y, tw, th, 100, 60, 20);

    int star_size = cw * 4 / 100; if (star_size < 6) star_size = 6;
    g->rect(center_x - star_size/2, y3 - h3 - star_size, star_size, star_size, 255, 215, 0);

    float base_phase = (float)C->frame * 0.001f;
    
    int ball_r = cw * 4 / 100; 
    if (ball_r < 5) ball_r = 5;
    if (ball_r > 10) ball_r = 10;
    
    struct { int bx, by; float offset; } balls[] = {
        {center_x - w1/3, y1 - h1/2, 0.00f},
        {center_x + w1/3, y1 - h1/2, 0.20f},
        {center_x,        y1 - h1/3, 0.40f},
        {center_x - w2/3, y2 - h2/2, 0.60f},
        {center_x + w2/3, y2 - h2/2, 0.80f},
        {center_x,        y3 - h3/2, 0.10f}
    };
    int nballs = sizeof(balls) / sizeof(balls[0]);
    
    for (int i = 0; i < nballs; i++) {
        u8 col[3];
        get_palette_color(base_phase + balls[i].offset, col);
        draw_ball(g, balls[i].bx, balls[i].by, ball_r, col[0], col[1], col[2], cx, cy, cw, ch);
    }
}
/* Кстати всех с новым годом! */
