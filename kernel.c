/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
kernel - APSys 00.05 */

#include "key.h"
#include "asyxbox.h"
#include "sound.h"
#include "mouse.h"
#include "shell.h"
#include "diskmgr.h"
#include "roomfs.h"
#include "colors.h"
#include "cube.h"
#include "jaro.h"
#include "calc.h"
#include "chess.h"
#include "balls.h"
#include "power.h"

typedef unsigned char       uint8_t;
typedef unsigned short      uint16_t;
typedef unsigned int        uint32_t;
typedef unsigned long long  uint64_t;
typedef unsigned long       size_t;
typedef uint8_t  u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

#define NULL ((void*)0)
#define LINE_MAX 128

typedef struct {
    uint32_t flags;
    uint32_t mem_lower, mem_upper, boot_device, cmdline, mods_count, mods_addr;
    uint32_t syms1, syms2, syms3, syms4;
    uint32_t mmap_length, mmap_addr, drives_length, drives_addr;
    uint32_t config_table, boot_loader_name, apm_table;
    uint32_t vbe_control_info, vbe_mode_info;
    uint16_t vbe_mode, vbe_interface_seg, vbe_interface_off, vbe_interface_len;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch, framebuffer_width, framebuffer_height;
    uint8_t  framebuffer_bpp, framebuffer_type;
    uint8_t  color_info[6];
} __attribute__((packed)) multiboot_info_t;

static volatile uint8_t* hw_vram   = NULL;
static uint32_t          hw_pitch  = 0;
static uint32_t          hw_width  = 0;
static uint32_t          hw_height = 0;
static uint8_t           hw_bpp    = 0;
static uint8_t*          fb        = 0;

static uint32_t virt_width  = 1024;
static uint32_t virt_height = 768;

static int cli_cy = 16;
static int cli_cx = 16;
static uint32_t sh_r = 0, sh_g = 8, sh_b = 16;
static inline uint32_t pack_color(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << sh_r) | ((uint32_t)g << sh_g) | ((uint32_t)b << sh_b);
}

static inline void outb_p(u16 p, u8 v){ asm volatile("outb %0,%1":: "a"(v), "Nd"(p)); }
static inline void outw_p(u16 p,u16 v){ asm volatile("outw %0,%1":: "a"(v), "Nd"(p)); }
static inline void outl_p(u16 p,u32 v){ asm volatile("outl %0,%1":: "a"(v), "Nd"(p)); }
static inline u8   inb_p (u16 p){ u8 v; asm volatile("inb %1,%0": "=a"(v): "Nd"(p)); return v; }
static inline u16  inw_p (u16 p){ u16 v; asm volatile("inw %1,%0": "=a"(v): "Nd"(p)); return v; }
static inline u32  inl_p (u16 p){ u32 v; asm volatile("inl %1,%0": "=a"(v): "Nd"(p)); return v; }
static inline void wrmsr(uint32_t msr, uint32_t lo, uint32_t hi) {
    asm volatile("wrmsr" :: "c"(msr), "a"(lo), "d"(hi));
}
static inline void rdmsr(uint32_t msr, uint32_t *lo, uint32_t *hi) {
    asm volatile("rdmsr" : "=a"(*lo), "=d"(*hi) : "c"(msr));
}

static void enable_write_combining(uint32_t base, uint32_t size_bytes) {
    uint32_t lo, hi;
    uint32_t eax, ebx, ecx, edx;

    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(1));
    if (!(edx & (1u << 12))) return;

    rdmsr(0xFE, &lo, &hi);
    int num_var = (int)(lo & 0xFF);
    if (num_var <= 0) return;
    if (num_var > 8) num_var = 8;

    uint32_t aligned_base = base & ~0xFFFFFu;
    uint32_t need = size_bytes + (base - aligned_base);
    uint32_t sz = 1024u * 1024u;
    while (sz < need && sz < (256u * 1024u * 1024u)) sz <<= 1;

    int idx = -1;
    for (int i = 0; i < num_var; ++i) {
        rdmsr(0x201 + i * 2, &lo, &hi);
        if (!(lo & (1u << 11))) { idx = i; break; }
    }
    if (idx < 0) idx = num_var - 1;

    uint32_t def_lo, def_hi;
    rdmsr(0x2FF, &def_lo, &def_hi);
    wrmsr(0x2FF, def_lo & ~(1u << 11), def_hi);
    asm volatile("wbinvd");

    wrmsr(0x200 + idx * 2, aligned_base | 0x01u, 0);
    uint32_t mask_lo = (~(sz - 1)) & 0xFFFFF000u;
    wrmsr(0x201 + idx * 2, mask_lo | (1u << 11), 0x0Fu);

    asm volatile("wbinvd");
    wrmsr(0x2FF, def_lo | (1u << 11), def_hi);
}

#define FB_MAX_BYTES (4096u * 2304u * 4u)
static uint8_t back_fb[FB_MAX_BYTES] __attribute__((aligned(64)));
static int back_on = 0;

static void gfx_enable_backbuffer(void){
    uint32_t need = hw_height * hw_pitch;
    if(need && need <= FB_MAX_BYTES){
        back_on = 1;
        fb = back_fb;
    } else {
        back_on = 0;
        fb = (uint8_t*)(unsigned long)hw_vram;
    }
}

static void gfx_present(void){
    if(!back_on || !hw_vram) return;
    uint32_t bytes = hw_height * hw_pitch;
    uint8_t* dst = (uint8_t*)(unsigned long)hw_vram;
    uint64_t *d = (uint64_t*)dst;
    uint64_t *s = (uint64_t*)back_fb;
    uint32_t q = bytes / 8;
    uint32_t i = 0;
    for(; i + 8 <= q; i += 8){
        d[i]   = s[i];   d[i+1] = s[i+1];
        d[i+2] = s[i+2]; d[i+3] = s[i+3];
        d[i+4] = s[i+4]; d[i+5] = s[i+5];
        d[i+6] = s[i+6]; d[i+7] = s[i+7];
    }
    for(; i < q; ++i) d[i] = s[i];
    uint32_t tail = q * 8;
    for(uint32_t k = tail; k < bytes; ++k) dst[k] = back_fb[k];
}

static inline void fill_raw_fast(int x, int y, int w, int h, uint32_t color) {
    if (!fb || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x >= (int)hw_width || y >= (int)hw_height) return;
    if (x + w > (int)hw_width)  w = (int)hw_width  - x;
    if (y + h > (int)hw_height) h = (int)hw_height - y;
    if (w <= 0 || h <= 0) return;

    if (hw_bpp == 32) {
        for (int row = y; row < y + h; ++row) {
            uint32_t *line = (uint32_t*)(fb + (uint32_t)row * hw_pitch) + x;
            int col = 0;
            for (; col + 8 <= w; col += 8) {
                line[col]   = color; line[col+1] = color;
                line[col+2] = color; line[col+3] = color;
                line[col+4] = color; line[col+5] = color;
                line[col+6] = color; line[col+7] = color;
            }
            for (; col + 4 <= w; col += 4) {
                line[col]   = color; line[col+1] = color;
                line[col+2] = color; line[col+3] = color;
            }
            for (; col < w; ++col) line[col] = color;
        }
    } else {
        uint32_t bpp = hw_bpp / 8;
        uint8_t c0 = (uint8_t)(color & 0xFF);
        uint8_t c1 = (uint8_t)((color >> 8) & 0xFF);
        uint8_t c2 = (uint8_t)((color >> 16) & 0xFF);
        for (int row = y; row < y + h; ++row) {
            uint8_t *line = fb + (uint32_t)row * hw_pitch + (uint32_t)x * bpp;
            for (int col = 0; col < w; ++col) {
                line[col*bpp + 0] = c0;
                line[col*bpp + 1] = c1;
                line[col*bpp + 2] = c2;
            }
        }
    }
}

typedef struct {
    uint8_t r0, r1, r2, r3, r4, r5, r6, r7, r8, r9, r10, r11, r12, r13, r14, r15;
} glyph_t;

static glyph_t get_glyph(uint8_t ch) {
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    static const glyph_t g_empty = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
    static const glyph_t g_dash  = {0,0,0,0,0x7E,0x7E,0,0,0,0,0,0,0,0,0,0};
    static const glyph_t g_plus  = {0,0,0,0x18,0x18,0x7E,0x7E,0x18,0x18,0,0,0,0,0,0,0};
    static const glyph_t g_eq    = {0,0,0,0,0x7E,0,0x7E,0,0,0,0,0,0,0,0,0};
    static const glyph_t g_dot   = {0,0,0,0,0,0,0,0,0,0x18,0x18,0,0,0,0,0};
    static const glyph_t g_comma = {0,0,0,0,0,0,0,0,0x18,0x18,0x30,0,0,0,0,0};
    static const glyph_t g_slash = {0,0,0x02,0x06,0x0C,0x18,0x30,0x60,0xC0,0x80,0,0,0,0,0,0};
    static const glyph_t g_colon = {0,0,0,0x18,0x18,0,0,0x18,0x18,0,0,0,0,0,0,0};
    static const glyph_t g_lt    = {0,0,0x06,0x0C,0x18,0x30,0x60,0x30,0x18,0x0C,0x06,0,0,0,0,0};
    static const glyph_t g_gt    = {0,0,0x60,0x30,0x18,0x0C,0x06,0x0C,0x18,0x30,0x60,0,0,0,0,0};
    static const glyph_t g_lbr   = {0,0,0x3C,0x30,0x30,0x30,0x30,0x30,0x30,0x30,0x3C,0,0,0,0,0};
    static const glyph_t g_rbr   = {0,0,0x3C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x0C,0x3C,0,0,0,0,0};
    static const glyph_t g_lpar  = {0,0,0x0C,0x18,0x30,0x30,0x30,0x30,0x30,0x18,0x0C,0,0,0,0,0};
    static const glyph_t g_rpar  = {0,0,0x30,0x18,0x0C,0x0C,0x0C,0x0C,0x0C,0x18,0x30,0,0,0,0,0};
    static const glyph_t g_und   = {0,0,0,0,0,0,0,0,0,0,0,0xFF,0,0,0,0};
    static const glyph_t g_excl  = {0,0,0x18,0x18,0x18,0x18,0x18,0,0,0x18,0x18,0,0,0,0,0};
    static const glyph_t g_qmark = {0,0,0x3C,0x66,0x06,0x0C,0x18,0x18,0,0x18,0x18,0,0,0,0,0};
    static const glyph_t g_quot  = {0,0,0x66,0x66,0x66,0x22,0,0,0,0,0,0,0,0,0,0};
    static const glyph_t g_apos  = {0,0,0x18,0x18,0x18,0x08,0,0,0,0,0,0,0,0,0,0};
    static const glyph_t g_star  = {0,0,0,0x66,0x3C,0xFF,0x3C,0x66,0,0,0,0,0,0,0,0};
    static const glyph_t g_pct   = {0,0,0xC2,0xC6,0x0C,0x18,0x30,0x66,0x46,0,0,0,0,0,0,0};
    static const glyph_t g_amp   = {0,0,0x38,0x6C,0x38,0x76,0xDC,0xCC,0x76,0,0,0,0,0,0,0};
    static const glyph_t g_pipe  = {0,0,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0,0,0,0,0,0,0};
    static const glyph_t g_semi  = {0,0,0,0,0x18,0x18,0,0,0x18,0x18,0x30,0,0,0,0,0};
    static const glyph_t g_lbrace= {0,0,0x0E,0x18,0x18,0x70,0x18,0x18,0x0E,0,0,0,0,0,0,0};
    static const glyph_t g_rbrace= {0,0,0x70,0x18,0x18,0x0E,0x18,0x18,0x70,0,0,0,0,0,0,0};
    static const glyph_t g_hash  = {0,0,0x6C,0x6C,0xFE,0x6C,0xFE,0x6C,0x6C,0,0,0,0,0,0,0};
    static const glyph_t g_at    = {0,0,0x7C,0xC6,0xDE,0xDE,0xDE,0xC0,0x78,0,0,0,0,0,0,0};
    static const glyph_t g_dollar= {0,0,0x18,0x7E,0xC0,0x7C,0x06,0xFC,0x18,0,0,0,0,0,0,0};
    static const glyph_t g_caret = {0,0,0x10,0x38,0x6C,0xC6,0,0,0,0,0,0,0,0,0,0};
    static const glyph_t g_tilde = {0,0,0,0,0x76,0xDC,0,0,0,0,0,0,0,0,0,0};
    static const glyph_t g_bslash= {0,0,0x80,0xC0,0x60,0x30,0x18,0x0C,0x06,0x02,0,0,0,0,0,0};
    static const glyph_t digits[] = {
        {0,0,0x3C,0x66,0xC6,0xCE,0xD6,0xE6,0xC6,0x66,0x3C,0,0,0,0,0},
        {0,0,0x18,0x38,0x78,0x18,0x18,0x18,0x18,0x18,0x7E,0,0,0,0,0},
        {0,0,0x7C,0xC6,0x06,0x0C,0x18,0x30,0x60,0xC6,0xFE,0,0,0,0,0},
        {0,0,0x7C,0xC6,0x06,0x0C,0x38,0x0C,0x06,0xC6,0x7C,0,0,0,0,0},
        {0,0,0x0C,0x1C,0x3C,0x6C,0xCC,0xFE,0x0C,0x0C,0x1E,0,0,0,0,0},
        {0,0,0xFE,0x60,0x60,0x7C,0xC6,0x06,0x06,0xC6,0x7C,0,0,0,0,0},
        {0,0,0x3C,0x60,0xC0,0x7C,0xC6,0xC6,0xC6,0xC6,0x3C,0,0,0,0,0},
        {0,0,0xFE,0xC6,0x06,0x0C,0x18,0x30,0x30,0x30,0x30,0,0,0,0,0},
        {0,0,0x3C,0x66,0xC6,0x6C,0x38,0x6C,0xC6,0x66,0x3C,0,0,0,0,0},
        {0,0,0x3C,0x66,0xC6,0xC6,0x7E,0x06,0x06,0xC6,0x3C,0,0,0,0,0}
    };
    static const glyph_t letters[] = {
        {0,0,0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x66,0x66,0,0,0,0,0},
        {0,0,0xFC,0x66,0x66,0x66,0x7C,0x66,0x66,0x66,0xFC,0,0,0,0,0},
        {0,0,0x3C,0x66,0xC0,0xC0,0xC0,0xC0,0xC0,0x66,0x3C,0,0,0,0,0},
        {0,0,0xF8,0x6C,0x66,0x66,0x66,0x66,0x66,0x6C,0xF8,0,0,0,0,0},
        {0,0,0xFE,0x66,0x60,0x60,0x7C,0x60,0x60,0x66,0xFE,0,0,0,0,0},
        {0,0,0xFE,0x66,0x60,0x60,0x7C,0x60,0x60,0x60,0xF0,0,0,0,0,0},
        {0,0,0x3C,0x66,0xC0,0xC0,0xCE,0xC6,0xC6,0x66,0x3E,0,0,0,0,0},
        {0,0,0x66,0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x66,0,0,0,0,0},
        {0,0,0x3C,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x3C,0,0,0,0,0},
        {0,0,0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0xCC,0xCC,0x78,0,0,0,0,0},
        {0,0,0xE6,0x66,0x6C,0x78,0x78,0x6C,0x66,0x66,0xE6,0,0,0,0,0},
        {0,0,0xF0,0x60,0x60,0x60,0x60,0x60,0x62,0x66,0xFE,0,0,0,0,0},
        {0,0,0xC6,0xEE,0xFE,0xD6,0xC6,0xC6,0xC6,0xC6,0xC6,0,0,0,0,0},
        {0,0,0xC6,0xE6,0xF6,0xFE,0xDE,0xCE,0xC6,0xC6,0xC6,0,0,0,0,0},
        {0,0,0x3C,0x66,0xC6,0xC6,0xC6,0xC6,0xC6,0x66,0x3C,0,0,0,0,0},
        {0,0,0xFC,0x66,0x66,0x66,0x7C,0x60,0x60,0x60,0xF0,0,0,0,0,0},
        {0,0,0x3C,0x66,0xC6,0xC6,0xC6,0xC6,0xD6,0x7C,0x0E,0,0,0,0,0},
        {0,0,0xFC,0x66,0x66,0x66,0x7C,0x6C,0x66,0x66,0xE6,0,0,0,0,0},
        {0,0,0x3C,0x66,0xC0,0x60,0x3C,0x06,0xC6,0x66,0x3C,0,0,0,0,0},
        {0,0,0xFF,0x18,0x18,0x18,0x18,0x18,0x18,0x18,0x3C,0,0,0,0,0},
        {0,0,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0,0,0,0,0},
        {0,0,0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x18,0,0,0,0,0},
        {0,0,0xC6,0xC6,0xC6,0xC6,0xD6,0xFE,0xEE,0xC6,0xC6,0,0,0,0,0},
        {0,0,0xC6,0x6C,0x38,0x18,0x38,0x6C,0xC6,0xC6,0xC6,0,0,0,0,0},
        {0,0,0x66,0x66,0x66,0x3C,0x18,0x18,0x18,0x18,0x3C,0,0,0,0,0},
        {0,0,0xFE,0xC6,0x0C,0x18,0x30,0x60,0xC0,0xC6,0xFE,0,0,0,0,0}
    };

    if (ch >= '0' && ch <= '9') return digits[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return letters[ch - 'A'];
    if (ch == '-') return g_dash;
    if (ch == '+') return g_plus;
    if (ch == '=') return g_eq;
    if (ch == '.') return g_dot;
    if (ch == ',') return g_comma;
    if (ch == '/') return g_slash;
    if (ch == ':') return g_colon;
    if (ch == '<') return g_lt;
    if (ch == '>') return g_gt;
    if (ch == '[') return g_lbr;
    if (ch == ']') return g_rbr;
    if (ch == '(') return g_lpar;
    if (ch == ')') return g_rpar;
    if (ch == '_') return g_und;
    if (ch == '!') return g_excl;
    if (ch == '?') return g_qmark;
    if (ch == '"') return g_quot;
    if (ch == '\'') return g_apos;
    if (ch == '*') return g_star;
    if (ch == '%') return g_pct;
    if (ch == '&') return g_amp;
    if (ch == '|') return g_pipe;
    if (ch == ';') return g_semi;
    if (ch == '{') return g_lbrace;
    if (ch == '}') return g_rbrace;
    if (ch == '#') return g_hash;
    if (ch == '@') return g_at;
    if (ch == '$') return g_dollar;
    if (ch == '^') return g_caret;
    if (ch == '~') return g_tilde;
    if (ch == '\\') return g_bslash;
    return g_empty;
}

static void set_dynamic_resolution(uint32_t w, uint32_t h) {
    if (w > hw_width) w = hw_width;
    if (h > hw_height) h = hw_height;
    virt_width = w;
    virt_height = h;
}

static void draw_rect_raw(int rx, int ry, int rw, int rh, uint8_t r, uint8_t g, uint8_t b) {
    fill_raw_fast(rx, ry, rw, rh, pack_color(r,g,b));
}

static void draw_rect(int x, int y, int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    int rx = (x * (int)hw_width) / (int)virt_width;
    int ry = (y * (int)hw_height) / (int)virt_height;
    int rw = (w * (int)hw_width) / (int)virt_width;
    int rh = (h * (int)hw_height) / (int)virt_height;
    if (rw < 1 && w > 0) rw = 1;
    if (rh < 1 && h > 0) rh = 1;
    fill_raw_fast(rx, ry, rw, rh, pack_color(r,g,b));
}

static void draw_char(uint8_t ch, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    mouse_note_char(ch, x, y, r, g, b);
    glyph_t gd = get_glyph(ch);
    const uint8_t *rows = (const uint8_t*)&gd;

    int rx = (x * (int)hw_width) / (int)virt_width;
    int ry = (y * (int)hw_height) / (int)virt_height;
    int px_w = ((int)hw_width  + (int)virt_width  - 1) / (int)virt_width;
    int px_h = ((int)hw_height + (int)virt_height - 1) / (int)virt_height;
    if (px_w < 1) px_w = 1;
    if (px_h < 1) px_h = 1;

    uint32_t color = pack_color(r,g,b);

    for (int row = 0; row < 16; ++row) {
        uint8_t bits = rows[row];
        if (!bits) continue;
        int col = 0;
        while (col < 8) {
            if (!(bits & (0x80 >> col))) { col++; continue; }
            int start = col;
            while (col < 8 && (bits & (0x80 >> col))) col++;
            fill_raw_fast(rx + start * px_w, ry + row * px_h,
                          (col - start) * px_w, px_h, color);
        }
    }
}

static void print_str(const char* str, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    int cx = x;
    while (*str) {
        if (*str == '\n') { cx = x; y += 18; }
        else { draw_char((uint8_t)(*str), cx, y, r, g, b); cx += 8; }
        ++str;
    }
}

static void print_hex(uint32_t val, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    const char hex[] = "0123456789ABCDEF";
    draw_char('0', x, y, r, g, b);
    draw_char('X', x + 8, y, r, g, b);
    for (int i = 0; i < 8; ++i) {
        uint8_t nib = (val >> ((7 - i) * 4)) & 0xF;
        draw_char((uint8_t)hex[nib], x + 16 + i * 8, y, r, g, b);
    }
}

static int print_dec(uint32_t val, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    if (val == 0) { draw_char('0', x, y, r, g, b); return x + 8; }
    uint32_t div = 1000000000U;
    int started = 0, cx = x;
    while (div > 0) {
        uint32_t digit = val / div;
        if (digit > 0 || started) {
            draw_char((uint8_t)('0' + digit), cx, y, r, g, b);
            cx += 8; started = 1;
        }
        val %= div; div /= 10;
    }
    return cx;
}

static void draw_checkerboard_wallpaper(void) {
    if (!fb) return;
    int tile = 4;
    uint32_t c_light = pack_color(235,235,235);
    uint32_t c_dark  = pack_color(165,165,165);

    if (hw_bpp == 32) {
        for (uint32_t row = 0; row < hw_height; ++row) {
            uint32_t *line = (uint32_t*)(fb + row * hw_pitch);
            int white_row = ((row / tile) & 1) == 0;
            uint32_t col = 0;
            while (col < hw_width) {
                int blk = tile - (int)(col % (uint32_t)tile);
                if ((uint32_t)blk > hw_width - col) blk = (int)(hw_width - col);
                int is_white = white_row ^ (((col / (uint32_t)tile) & 1) == 0);
                uint32_t c = is_white ? c_light : c_dark;
                for (int k = 0; k < blk; ++k) line[col + k] = c;
                col += (uint32_t)blk;
            }
        }
    } else {
        uint32_t bpp = hw_bpp / 8;
        for (uint32_t row = 0; row < hw_height; ++row) {
            uint8_t *line = fb + row * hw_pitch;
            int white_row = ((row / (uint32_t)tile) & 1) == 0;
            for (uint32_t col = 0; col < hw_width; ++col) {
                int is_white = white_row ^ (((col / (uint32_t)tile) & 1) == 0);
                uint8_t c = is_white ? 235 : 165;
                uint32_t off = col * bpp;
                line[off+0] = c; line[off+1] = c; line[off+2] = c;
            }
        }
    }
}

static void boot_menu_draw(uint32_t ram_mb){
    fill_raw_fast(0, 0, (int)hw_width, (int)hw_height, pack_color(0,0,0));

    int x = 24, y = 24;
    print_str("Welcome to APSYS v00.05!", x, y, 100, 230, 140);
    y += 20;
    print_str("ASYA OPERATING SYSTEM", x, y, 130, 138, 150);
    y += 20;
    print_str("---------------------", x, y, 70, 76, 88);
    y += 28;

    print_str("MEMORY : ", x, y, 150, 158, 172);
    int cx = print_dec(ram_mb, x + 80, y, 240, 240, 240);
    print_str(" MB", cx, y, 150, 158, 172);
    y += 20;

    print_str("VIDEO  : ", x, y, 150, 158, 172);
    cx = print_dec(hw_width, x + 80, y, 240, 240, 240);
    print_str(" X ", cx, y, 150, 158, 172); cx += 24;
    cx = print_dec(hw_height, cx, y, 240, 240, 240);
    print_str(" X ", cx, y, 150, 158, 172); cx += 24;
    cx = print_dec(hw_bpp, cx, y, 240, 240, 240);
    print_str(" BPP", cx, y, 150, 158, 172);
    y += 20;

    print_str("RENDER : ", x, y, 150, 158, 172);
    if(back_on) print_str("RAM BACKBUFFER", x + 80, y, 100, 230, 140);
    else        print_str("DIRECT VRAM (SLOW)", x + 80, y, 240, 140, 110);
    y += 36;

    print_str("SELECT OPTION:", x, y, 210, 216, 228);
    y += 28;

    print_str("1) BOOT IN ARTHEDESKTOP", x + 16, y,        235, 235, 235); y += 24;
    print_str("2) BOOT IN TERMINAL",     x + 16, y,        235, 235, 235); y += 24;
    print_str("3) REBOOT",               x + 16, y,        235, 235, 235); y += 24;
    print_str("4) SHUTDOWN",             x + 16, y,        235, 235, 235); y += 36;

    print_str("----------------------------------------", x, y, 70, 76, 88);
    y += 20;
    print_str("PRESS 1-4.  DEFAULT: TERMINAL", x, y, 120, 128, 142);

    gfx_present();
}

static void cli_newline_check(void) {
    cli_cy += 18;
    if (cli_cy > (int)virt_height - 28) {
        draw_rect(0, 0, virt_width, virt_height, 10, 12, 16);
        mouse_note_clear(0, 0, (int)virt_width, (int)virt_height);
        cli_cy = 16; cli_cx = 16;
    }
}

static void ab_print_line(const char* text, uint8_t r, uint8_t g, uint8_t b) {
    cli_newline_check();
    print_str(text, 16, cli_cy, r, g, b);
    int n=0; while(text[n])n++;
    cli_cx = 16 + n * 8;
}

static void ab_print_raw(const char* text, uint8_t r, uint8_t g, uint8_t b) {
    while(*text){
        if(cli_cx > (int)virt_width-24) break;
        draw_char((uint8_t)*text, cli_cx, cli_cy, r, g, b);
        cli_cx += 8; text++;
    }
}

static void ab_pump(void){ gfx_present(); }

static void ab_print_num(const char* prefix, uint32_t val, const char* suffix,
                         uint8_t r, uint8_t g, uint8_t b) {
    cli_newline_check();
    int cx = 16;
    while (*prefix) { draw_char((uint8_t)(*prefix), cx, cli_cy, r, g, b); cx += 8; prefix++; }
    cx = print_dec(val, cx, cli_cy, r, g, b);
    print_str(suffix, cx, cli_cy, r, g, b);
}

static void render_cli_line(int start_x, int cy, char* buf, int len, int cursor) {
    draw_rect(start_x, cy, virt_width - start_x, 18, 10, 12, 16);
    mouse_note_clear(start_x, cy, (int)virt_width - start_x, 18);
    for (int i = 0; i < len; ++i) {
        int px = start_x + i * 8;
        uint8_t ch = (uint8_t)buf[i];
        if (i == cursor) {
            draw_rect(px, cy, 8, 16, 230, 230, 230);
            draw_char(ch, px, cy, 10, 12, 16);
        } else {
            draw_char(ch, px, cy, 255, 255, 255);
        }
    }
    if (cursor == len) draw_char('_', start_x + cursor * 8, cy, 255, 255, 255);
}

static void cli_resume(void) {
    gfx_enable_backbuffer();
    draw_rect(0, 0, virt_width, virt_height, 10, 12, 16);
    mouse_note_clear(0, 0, (int)virt_width, (int)virt_height);
    cli_cy = 16; cli_cx = 16;
}

static void fill_gfx(gui_gfx_t *g){
    g->vram=hw_vram; g->pitch=hw_pitch;
    g->hw_w=hw_width; g->hw_h=hw_height; g->bpp=hw_bpp;
    g->virt_w=virt_width; g->virt_h=virt_height;
    g->rect=draw_rect; g->ch=draw_char; g->str=print_str;
    g->wallpaper=draw_checkerboard_wallpaper;
    g->enable_bb=gfx_enable_backbuffer;
    g->present=gfx_present;
}

static void cli_run_demo(int sig) {
    if (sig != ASYXBOX_SIGNAL_OPEN_COLORS &&
        sig != ASYXBOX_SIGNAL_OPEN_CUBE &&
        sig != ASYXBOX_SIGNAL_OPEN_CUBE_4D &&
        sig != ASYXBOX_SIGNAL_OPEN_CALC) return;
    gui_gfx_t cg; fill_gfx(&cg);
    if      (sig==ASYXBOX_SIGNAL_OPEN_COLORS)  colors_run_cli(&cg);
    else if (sig==ASYXBOX_SIGNAL_OPEN_CUBE)    cube_run_cli(&cg);
    else if (sig==ASYXBOX_SIGNAL_OPEN_CUBE_4D) cube_run_cli_4d(&cg);
    else if (sig==ASYXBOX_SIGNAL_OPEN_CALC)    calc_run_cli(&cg);
    cli_resume();
}

static void cli_run_balls(asyxbox_ctx_t* cx) {
    (void)cx;
    gui_gfx_t cg; fill_gfx(&cg);
    balls_run_cli(&cg);
    cli_resume();
}

static void cli_run_chess(asyxbox_ctx_t* cx) {
    (void)cx;
    gui_gfx_t cg; fill_gfx(&cg);
    chess_run_cli(&cg);
    cli_resume();
}

static void cli_run_editor(asyxbox_ctx_t* cx) {
    gui_gfx_t cg; fill_gfx(&cg);
    jaro_run_cli(&cg, cx->edit_vol, cx->edit_path, cx->edit_name);
    cli_resume();
}

static int launch_gui_mode(multiboot_info_t* mboot) {
    gui_gfx_t g; fill_gfx(&g);
    gfx_enable_backbuffer();
    return shell_run(&g, mboot->mem_lower, mboot->mem_upper);
}

static int launch_cli_mode(multiboot_info_t* mboot) {
    gfx_enable_backbuffer();
    draw_rect(0, 0, virt_width, virt_height, 10, 12, 16);

    asyxbox_ctx_t ab_ctx;
    ab_ctx.mem_lower_kb=mboot->mem_lower;
    ab_ctx.mem_upper_kb=mboot->mem_upper;
    ab_ctx.virt_w=virt_width; ab_ctx.virt_h=virt_height;
    ab_ctx.hw_w=hw_width;     ab_ctx.hw_h=hw_height;
    ab_ctx.bpp=hw_bpp;
    ab_ctx.print_line=ab_print_line;
    ab_ctx.print_num=ab_print_num;
    ab_ctx.print_raw=ab_print_raw;
    ab_ctx.pump=ab_pump;
    ab_ctx.signal=0;

    mouse_video_t mv;
    mv.vram=hw_vram; mv.pitch=hw_pitch;
    mv.hw_w=hw_width; mv.hw_h=hw_height; mv.bpp=hw_bpp;
    mv.virt_w=virt_width; mv.virt_h=virt_height;
    mv.bg_r=10; mv.bg_g=12; mv.bg_b=16;
    mv.rect=draw_rect; mv.glyph=draw_char;

    int have_mouse=mouse_init(&mv);
    mouse_cons_setup(16,8,18);
    mouse_enable_buttons(MOUSE_B1);

    int start_x=64;
    cli_cy=16; cli_cx=16;
    int max_cols=((int)virt_width-start_x-24)/8;
    if (max_cols > LINE_MAX-2) max_cols = LINE_MAX-2;

    char line[LINE_MAX];
    int len=0, cursor=0;

    print_str("asya-> ", 16, cli_cy, 100,230,140);
    render_cli_line(start_x, cli_cy, line, len, cursor);

    if (!have_mouse) {
        cli_newline_check();
        print_str("MOUSE: PS/2 NOT DETECTED - KEYBOARD ONLY", 16, cli_cy, 240,110,110);
        cli_newline_check();
        print_str("asya-> ", 16, cli_cy, 100,230,140);
        render_cli_line(start_x, cli_cy, line, len, cursor);
    }

    mouse_show();
    gfx_present();

    for (;;) {
        int k=key_poll();
        mouse_frame();

        char selbuf[LINE_MAX];
        int seln=mouse_take_exec(selbuf, LINE_MAX);

        if (seln > 0) {
            mouse_hide();
            cli_newline_check();
            print_str("asya-> ", 16, cli_cy, 100,230,140);
            print_str(selbuf, start_x, cli_cy, 255,255,255);

            ab_ctx.signal=0;
            asyxbox_exec(selbuf, seln, &ab_ctx);
            int sig=ab_ctx.signal; ab_ctx.signal=0;

            if (sig==ASYXBOX_SIGNAL_SWITCH_ARTHE) { mouse_hide(); gfx_present(); return ASYXBOX_SIGNAL_SWITCH_ARTHE; }
            if (sig==ASYXBOX_SIGNAL_OPEN_EDITOR) cli_run_editor(&ab_ctx);
            else if (sig==ASYXBOX_SIGNAL_OPEN_CHESS) cli_run_chess(&ab_ctx);
            else if (sig==ASYXBOX_SIGNAL_OPEN_BALLS) cli_run_balls(&ab_ctx);
            else cli_run_demo(sig);

            if (sig==ASYXBOX_SIGNAL_CLEAR || sig==ASYXBOX_SIGNAL_SWITCH_TERMINAL) {
                draw_rect(0,0,virt_width,virt_height,10,12,16);
                mouse_note_clear(0,0,(int)virt_width,(int)virt_height);
                cli_cy=16; cli_cx=16;
            }

            len=0; cursor=0;
            cli_newline_check();
            print_str("asya-> ", 16, cli_cy, 100,230,140);
            render_cli_line(start_x, cli_cy, line, len, cursor);
            mouse_show();
            gfx_present();
        }

        if (k != KEY_NONE) {
            mouse_hide();
            key_modifiers_t m; key_get_modifiers(&m);

            draw_rect(virt_width-260, 16, 250, 18, 10,12,16);
            if (m.shift)    print_str("[SHF]", virt_width-250, 16, 255,220,90);
            if (m.ctrl)     print_str("[CTL]", virt_width-200, 16, 255,120,120);
            if (m.alt)      print_str("[ALT]", virt_width-150, 16, 120,200,255);
            if (m.capslock) print_str("[CAP]", virt_width-100, 16, 120,240,140);

            if (k==KEY_ENTER) {
                render_cli_line(start_x, cli_cy, line, len, -1);
                line[len]=0;
                ab_ctx.signal=0;
                asyxbox_exec(line, len, &ab_ctx);
                int sig=ab_ctx.signal; ab_ctx.signal=0;

                if (sig==ASYXBOX_SIGNAL_SWITCH_ARTHE) { mouse_hide(); gfx_present(); return ASYXBOX_SIGNAL_SWITCH_ARTHE; }
                if (sig==ASYXBOX_SIGNAL_OPEN_EDITOR) cli_run_editor(&ab_ctx);
                else if (sig==ASYXBOX_SIGNAL_OPEN_CHESS) cli_run_chess(&ab_ctx);
                else if (sig==ASYXBOX_SIGNAL_OPEN_BALLS) cli_run_balls(&ab_ctx);
                else cli_run_demo(sig);

                if (sig==ASYXBOX_SIGNAL_CLEAR || sig==ASYXBOX_SIGNAL_SWITCH_TERMINAL) {
                    draw_rect(0,0,virt_width,virt_height,10,12,16);
                    mouse_note_clear(0,0,(int)virt_width,(int)virt_height);
                    cli_cy=16; cli_cx=16;
                }

                cli_newline_check();
                len=0; cursor=0;
                print_str("asya-> ", 16, cli_cy, 100,230,140);
                render_cli_line(start_x, cli_cy, line, len, cursor);

            } else if (k==KEY_BACKSPACE) {
                if (cursor > 0) {
                    for (int i=cursor-1;i<len-1;++i) line[i]=line[i+1];
                    len--; cursor--;
                    render_cli_line(start_x, cli_cy, line, len, cursor);
                }
            } else if (k==KEY_LEFT) {
                if (cursor > 0) { cursor--; render_cli_line(start_x, cli_cy, line, len, cursor); }
            } else if (k==KEY_RIGHT) {
                if (cursor < len) { cursor++; render_cli_line(start_x, cli_cy, line, len, cursor); }
            } else if (k==KEY_TAB) {
                for (int s=0;s<4 && len<max_cols;++s) {
                    for (int i=len;i>cursor;--i) line[i]=line[i-1];
                    line[cursor]=' '; len++; cursor++;
                }
                render_cli_line(start_x, cli_cy, line, len, cursor);
            } else if (k >= 32 && k <= 126) {
                if (len < max_cols && !m.ctrl) {
                    for (int i=len;i>cursor;--i) line[i]=line[i-1];
                    line[cursor]=(char)k; len++; cursor++;
                    render_cli_line(start_x, cli_cy, line, len, cursor);
                }
            }
            mouse_show();
            gfx_present();
        }
        asm volatile("pause");
    }
    return 0;
}

static inline uint64_t rdtsc_now(void) {
    uint32_t lo, hi;
    asm volatile ("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

static uint64_t tsc_per_ms = 2000000ULL;
static void calibrate_tsc(void){
    u8 old = inb_p(0x61);
    outb_p(0x43, 0xB0);
    outb_p(0x42, 0x9C);
    outb_p(0x42, 0x2E);
    outb_p(0x61, (u8)((old & 0xFD) | 0x01));
    uint64_t t0 = rdtsc_now();
    for(int g=0; g<40000000; ++g){
        if(inb_p(0x61) & 0x20) break;
    }
    uint64_t t1 = rdtsc_now();
    outb_p(0x61, old);
    uint64_t d = (t1 - t0) / 10ULL;
    if(d > 100000ULL && d < 20000000ULL) tsc_per_ms = d;
}

static void detect_color_order(multiboot_info_t* mboot){
    sh_r = 16; sh_g = 8; sh_b = 0;
    u32 mi = mboot->vbe_mode_info;
    if(mi >= 0x1000 && mi < 0x100000){
        volatile u8 *p = (volatile u8*)(unsigned long)mi;
        u8 rsz  = p[31];
        u8 rpos = p[32];
        u8 gsz  = p[33];
        u8 gpos = p[34];
        u8 bsz  = p[35];
        u8 bpos = p[36];

        if(rsz == 8 && gsz == 8 && bsz == 8 &&
           rpos < 32 && gpos < 32 && bpos < 32 &&
           rpos != gpos && gpos != bpos && rpos != bpos){
            sh_r = rpos; sh_g = gpos; sh_b = bpos;
            return;
        }
    }

    if(mboot->framebuffer_type == 1){
        u8 rp = mboot->color_info[0];
        u8 rm = mboot->color_info[1];
        u8 gp = mboot->color_info[2];
        u8 gm = mboot->color_info[3];
        u8 bp = mboot->color_info[4];
        u8 bm = mboot->color_info[5];

        if(rm == 8 && gm == 8 && bm == 8 &&
           rp < 32 && gp < 32 && bp < 32 &&
           rp != gp && gp != bp && rp != bp){
            sh_r = rp; sh_g = gp; sh_b = bp;
            return;
        }
    }
}

void aes_kernel_main(uint32_t magic, multiboot_info_t* mboot) {
    if (magic != 0x2BADB002) { for(;;) asm volatile("hlt"); }
    if (!((mboot->flags & (1u << 12)) && mboot->framebuffer_addr != 0)) {
        for(;;) asm volatile("hlt");
    }

    hw_vram   = (volatile uint8_t*)(uint32_t)(mboot->framebuffer_addr);
    hw_pitch  = mboot->framebuffer_pitch;
    hw_width  = mboot->framebuffer_width;
    hw_height = mboot->framebuffer_height;
    hw_bpp    = mboot->framebuffer_bpp;
    fb        = (uint8_t*)(unsigned long)hw_vram;

    detect_color_order(mboot);
    enable_write_combining((uint32_t)mboot->framebuffer_addr, hw_height * hw_pitch);
    gfx_enable_backbuffer();

    if(!back_on){
        if(hw_width > 1920) hw_width = 1920;
        if(hw_height > 1080) hw_height = 1080;
        if(hw_pitch > hw_width * (hw_bpp/8)) hw_pitch = hw_width * (hw_bpp/8);
        gfx_enable_backbuffer();
    }

    calibrate_tsc();

    {
        extern void satasys_set_ramdisk(volatile void *ptr, uint64_t sectors);
        uint32_t ram_start_addr = 0x400000;
        uint32_t ram_end_addr   = 0x100000 + (mboot->mem_upper * 1024u);
        if (mboot->mem_upper > 8192 && ram_end_addr > ram_start_addr) {
            uint64_t ram_bytes = (uint64_t)(ram_end_addr - ram_start_addr);
            satasys_set_ramdisk((volatile void*)(unsigned long)ram_start_addr, ram_bytes / 512);
        }
    }

    key_init();
    sound_init();
    sound_boot_chime();
    diskmgr_ensure();

    {
        int bios = (int)((mboot->boot_device >> 24) & 0xFF);
        roomfs_set_boot_disk(bios >= 0x80 ? bios - 0x80 : -1);
    }

    set_dynamic_resolution(hw_width, hw_height);

    uint32_t ram_mb = (mboot->mem_upper + 1024u) / 1024u;

    boot_menu_draw(ram_mb);

    int chosen = -1;
    uint64_t t_start = rdtsc_now();
    uint64_t timeout = tsc_per_ms * 8000ULL;

    while (chosen < 0) {
        int k = key_poll();
        if (k >= '1' && k <= '4') { chosen = k - '1'; break; }
        if ((rdtsc_now() - t_start) > timeout) { chosen = 1; break; }
        asm volatile("pause");
    }

    if (chosen == 2) power_reboot();
    if (chosen == 3) power_shutdown();

    int mode = (chosen == 0) ? 1 : 0;

    for (;;) {
        if (mode == 0) {
            int ret = launch_cli_mode(mboot);
            if (ret == ASYXBOX_SIGNAL_SWITCH_ARTHE) mode = 1;
            else break;
        } else {
            int ret = launch_gui_mode(mboot);
            if (ret == ASYXBOX_SIGNAL_SWITCH_TERMINAL) mode = 0;
            else break;
        }
    }

    for (;;) asm volatile("hlt");
}
