/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO & Tinwo
asfetch - APSys 00.05 */
#include "asyxbox.h"

static const char *logo[] = {
    " *               -",
    " .=+            -=  ",
    " :  *          :+   +-",
    " .   +=        *     +-      .** ",
    " .      =-=--=-+:     ++  ",
    " .  + -              . :  -",
    " .  +.  .:    .+++=    -     +  +. ",
    "     +   .:   +     :.  *     ",
    "       +**=     = -   -  . ",
    "            . .         +  -",
    "            =   =:        *     . ",
    ".                          -.     . . ",
    "                           *        : ",
    "                           =-   := +: ",
    "........... ****************:. "
};

static const char *info_key[] = {
    "OS ", "KERNEL ", "SHELL ", "MEMORY ",
    "VIEWPORT ", "HARDWARE ", "COLOR ", "FETCH "
};

static const char *info_val[] = {
    "APSYS (ASYA OPERATING SYSTEM) ",
    "APSYS KERNEL (x86) ",
    "ASYXBOX SHELL ",
    " ",
    " ",
    " ",
    " ",
    "GUILLABLOO & TINWO (2026)"
};

static int slen(const char *s) {
    if (!s) return 0;
    int n = 0;
    while (s[n]) n++;
    return n;
}

static void raw_str(asyxbox_ctx_t *c, const char *s, uint8_t r, uint8_t g, uint8_t b) {
    if (c && c->print_raw && s) {
        c->print_raw(s, r, g, b);
    } else if (c && c->print_line && s) {
        c->print_line(s, r, g, b);
    }
}

static void raw_num(asyxbox_ctx_t *c, unsigned v, uint8_t r, uint8_t g, uint8_t b) {
    if (!c) return;
    char t[12];
    int n = 0;
    if (v == 0) t[n++] = '0';
    while (v && n < 11) {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    }
    char o[12];
    int p = 0;
    while (n > 0) o[p++] = t[--n];
    o[p] = 0;
    raw_str(c, o, r, g, b);
}

static void raw_pad(asyxbox_ctx_t *c, int n) {
    if (!c || n <= 0) return;
    static const char sp[] =
        "                                                                "
        "                                                                ";
    int max_len = sizeof(sp) - 1;
    if (n > max_len) n = max_len;

    char buf[65];
    int i;
    for(i=0; i<n && i<64; i++) buf[i] = ' ';
    buf[i] = 0;
    
    raw_str(c, buf, 0, 0, 0);
}

void app(asyxbox_ctx_t *ctx) {
    if (!ctx) return;
    if (!ctx->print_line) return;
    
    if (!ctx->print_raw) {

    }

    const int ROWS = 15;
    const int INFO = 8;
    const int LW = 40;
    int off = (ROWS - INFO) / 2;

    for (int r = 0; r < ROWS; ++r) {
        const char *line = (r < (int)(sizeof(logo)/sizeof(logo[0]))) ? logo[r] : "";
        raw_str(ctx, line, 100, 220, 240);
        
        int len = slen(line);
        int pad = LW - len;
        if (pad > 0) {
            raw_pad(ctx, pad);
        } else {
            raw_pad(ctx, 2);
        }

        int i = r - off;
        if (i >= 0 && i < INFO) {
            raw_str(ctx, "  ", 0, 0, 0);
            raw_str(ctx, info_key[i], 120, 240, 140);
            raw_str(ctx, ": ", 150, 150, 170);

            if (i == 3) {
                uint32_t total_kb = ctx->mem_lower_kb + ctx->mem_upper_kb;
                uint32_t total_mb = total_kb / 1024u;
                if (total_mb == 0) total_mb = 1;
                raw_num(ctx, total_mb, 220, 220, 220);
                raw_str(ctx, " MB", 220, 220, 220);
            } else if (i == 4) {
                raw_num(ctx, ctx->virt_w, 220, 220, 220);
                raw_str(ctx, " x ", 150, 150, 170);
                raw_num(ctx, ctx->virt_h, 220, 220, 220);
            } else if (i == 5) {
                raw_num(ctx, ctx->hw_w, 220, 220, 220);
                raw_str(ctx, " x ", 150, 150, 170);
                raw_num(ctx, ctx->hw_h, 220, 220, 220);
                raw_str(ctx, " NATIVE", 180, 180, 200);
            } else if (i == 6) {
                raw_num(ctx, (unsigned)ctx->bpp, 220, 220, 220);
                raw_str(ctx, " BPP LINEAR FB", 180, 180, 200);
            } else {
                const char *val = info_val[i];
                if (!val) val = "N/A";
                raw_str(ctx, val, 220, 220, 220);
            }
        }
        
        if (ctx->pump) {
            ctx->pump();
        }
    }
    
    if (ctx->print_line) {
        ctx->print_line("", 0, 0, 0);
    }
}
