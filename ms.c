/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
ms - APSys 00.05
MakeSpeaker, делаешь типо треки, воспроизводи на спикере! */

#include "ms.h"
#include "key.h"
#include "sound.h"
#include "asyxbox.h"
#define APSYS_FATWR 1
#if APSYS_FATWR
#include "fatwr.h"
#endif

typedef unsigned char u8;

static int ms_strlen(const char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

static char *ms_strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    if (c == 0) return (char *)s;
    return 0;
}

static float f_sin(float x) {
    const float PI = 3.14159265f, TWO = 6.28318530f;
    while (x >= TWO) x -= TWO;
    while (x < 0) x += TWO;
    if (x > PI) x -= TWO;
    if (x < -PI) x += TWO;
    float x2 = x * x, t = x, s = t;
    t *= -x2 / (2.0f * 3.0f); s += t;
    t *= -x2 / (4.0f * 5.0f); s += t;
    t *= -x2 / (6.0f * 7.0f); s += t;
    return s;
}

static float f_rand(float min, float max) {
    static unsigned long seed = 12345;
    seed = seed * 1103515245 + 12345;
    return min + (float)((seed >> 16) % 10000) / 10000.0f * (max - min);
}

static int parse_freq(const char *s) {
    if (s[0] == '_' || s[0] == ' ') return 0;
    if (s[0] >= '0' && s[0] <= '9') {
        int v = 0;
        while (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
        return v;
    }
    
    static const int base_freq[] = {262, 294, 330, 349, 392, 440, 494};
    int note = -1;
    if (s[0] == 'C' || s[0] == 'c') note = 0;
    else if (s[0] == 'D' || s[0] == 'd') note = 1;
    else if (s[0] == 'E' || s[0] == 'e') note = 2;
    else if (s[0] == 'F' || s[0] == 'f') note = 3;
    else if (s[0] == 'G' || s[0] == 'g') note = 4;
    else if (s[0] == 'A' || s[0] == 'a') note = 5;
    else if (s[0] == 'B' || s[0] == 'b') note = 6;
    
    if (note < 0) return 440;
    
    int freq = base_freq[note];
    s++;
    if (*s == '#' || *s == '+') { freq = (freq * 106) / 100; s++; }
    else if (*s == 'b' || *s == '-') { freq = (freq * 94) / 100; s++; }
    int oct = 4;
    if (*s >= '0' && *s <= '9') { oct = *s - '0'; s++; }
    while (oct > 4) { freq *= 2; oct--; }
    while (oct < 4) { freq /= 2; oct++; }
    
    return freq;
}

void ms_init(ms_t *M) {
    for (unsigned int i = 0; i < sizeof(*M); i++) ((u8*)M)[i] = 0;
    M->selected = -1;
    M->file_loaded = 0;
}

int ms_load(ms_t *M, int vol, const char *path, const char *name) {
    M->file_vol = vol;
    int i = 0;
    while (path[i] && i < 95) { M->file_path[i] = path[i]; i++; }
    M->file_path[i] = 0;
    i = 0;
    while (name[i] && i < 31) { M->file_name[i] = name[i]; i++; }
    M->file_name[i] = 0;
    M->file_loaded = 1;
    M->note_count = 0;

    static char buf[4096];
    char full[160];
    int p = 0;
    for (int i = 0; M->file_path[i] && p < 120; ++i) full[p++] = M->file_path[i];
    if (p && M->file_path[0]) full[p++] = '/';
    for (int i = 0; M->file_name[i] && p < 150; ++i) full[p++] = M->file_name[i];
    full[p] = 0;

    long n = fw_read(M->file_vol, full, (u8*)buf, sizeof(buf) - 1);
    
    if (n <= 0) {
        M->notes[0].freq_hz = 440; M->notes[0].duration = 0.5f;
        M->notes[1].freq_hz = 550; M->notes[1].duration = 0.5f;
        M->notes[2].freq_hz = 660; M->notes[2].duration = 1.0f;
        M->notes[3].freq_hz = 0;   M->notes[3].duration = 0.3f;
        M->notes[4].freq_hz = 880; M->notes[4].duration = 0.8f;
        M->note_count = 5;
        return 1;
    }

    buf[n] = 0;

    int li = 0;
    for (long i = 0; i < n && li < MS_MAX_NOTES; ) {
        while (i < n && (buf[i] == ' ' || buf[i] == '\n' || buf[i] == '\r' || buf[i] == '\t')) i++;
        if (i >= n) break;
        
        if (buf[i] == '#') {
            while (i < n && buf[i] != '\n') i++;
            continue;
        }

        int freq = 0;
        if (buf[i] == '_') {
            freq = 0;
            i++;
        } else {
            while (i < n && buf[i] >= '0' && buf[i] <= '9') {
                freq = freq * 10 + (buf[i] - '0');
                i++;
            }
        }

        while (i < n && buf[i] == ' ') i++;
        int dur_ms = 0;
        while (i < n && buf[i] >= '0' && buf[i] <= '9') {
            dur_ms = dur_ms * 10 + (buf[i] - '0');
            i++;
        }

        if (dur_ms <= 0) dur_ms = 500;

        M->notes[li].freq_hz = freq;
        M->notes[li].duration = (float)dur_ms / 1000.0f;
        li++;
    }

    if (li == 0) {
        M->notes[0].freq_hz = 440; M->notes[0].duration = 0.5f;
        M->notes[1].freq_hz = 550; M->notes[1].duration = 0.5f;
        M->notes[2].freq_hz = 660; M->notes[2].duration = 1.0f;
        M->notes[3].freq_hz = 0;   M->notes[3].duration = 0.3f;
        M->notes[4].freq_hz = 880; M->notes[4].duration = 0.8f;
        M->note_count = 5;
    } else {
        M->note_count = li;
    }

    return 1;
}

int ms_save(ms_t *M) {
    if (!M->file_loaded || M->file_name[0] == 0) return 0;

    static char save_buf[4096];
    int p = 0;

    const char *hdr = "# ACT Format v1\n";
    while (*hdr && p < 4000) save_buf[p++] = *hdr++;

    for (int i = 0; i < M->note_count && p < 3900; i++) {
        ms_note_t *n = &M->notes[i];

        if (n->freq_hz == 0) {
            save_buf[p++] = '_';
        } else {
            int v = n->freq_hz;
            char tmp[8]; int tn = 0;
            while (v > 0 && tn < 7) { tmp[tn++] = '0' + (v % 10); v /= 10; }
            while (tn > 0) save_buf[p++] = tmp[--tn];
        }

        save_buf[p++] = ' ';

        int dur_ms = (int)(n->duration * 1000);
        int v = dur_ms;
        char tmp[8]; int tn = 0;
        if (v == 0) tmp[tn++] = '0';
        while (v > 0 && tn < 7) { tmp[tn++] = '0' + (v % 10); v /= 10; }
        while (tn > 0) save_buf[p++] = tmp[--tn];

        save_buf[p++] = '\n';
    }
    save_buf[p] = 0;

    if (!fw_write(M->file_vol, M->file_path, M->file_name, (u8*)save_buf, (unsigned long)p)) {
        return 0;
    }

    return 1;
}

static void push_undo(ms_t *M) {
    if (M->undo_count >= MS_MAX_NOTES) return;
    for (int i = 0; i < M->note_count; i++) {
        M->undo_stack[M->undo_count * MS_MAX_NOTES + i] = M->notes[i];
    }
    M->undo_count++;
    M->redo_count = 0;
}

static void undo(ms_t *M) {
    if (M->undo_count <= 0) return;
    M->undo_count--;
    for (int i = 0; i < M->note_count; i++) {
        M->redo_stack[M->redo_count * MS_MAX_NOTES + i] = M->notes[i];
    }
    M->redo_count++;
    if (M->note_count > 0) M->note_count--;
}

static void redo(ms_t *M) {
    if (M->redo_count <= 0) return;
    M->redo_count--;
    if (M->note_count < MS_MAX_NOTES) M->note_count++;
}

static void add_note(ms_t *M, int freq, float dur) {
    if (M->note_count >= MS_MAX_NOTES) return;
    push_undo(M);
    M->notes[M->note_count].freq_hz = freq;
    M->notes[M->note_count].duration = dur;
    M->note_count++;
    M->selected = M->note_count - 1;
}

static void delete_note(ms_t *M) {
    if (M->selected < 0 || M->selected >= M->note_count) return;
    push_undo(M);
    for (int i = M->selected; i < M->note_count - 1; i++) {
        M->notes[i] = M->notes[i + 1];
    }
    M->note_count--;
    if (M->selected >= M->note_count) M->selected = M->note_count - 1;
}

void ms_tick(ms_t *M) {
    if (!M->playing) return;

    if (M->play_time > 0) {
        M->play_time -= 0.016f;
        if (M->play_time <= 0) {
            M->play_time = 0;
            M->current_note++;
        }
        return;
    }

    if (M->current_note >= M->note_count) {
        M->playing = 0;
        M->current_note = 0;
        return;
    }

    ms_note_t *n = &M->notes[M->current_note];
    
    sound_beep(n->freq_hz, (int)(n->duration * 1000));
    
    M->current_note++;
    
    for (int i = 0; i < 32; i++) {
        float target = 0;
        if (n->freq_hz > 0) {
            float norm = (float)n->freq_hz / 1000.0f;
            target = norm * 100.0f + f_rand(-10, 10);
            if (target < 5) target = 5;
            if (target > 100) target = 100;
        }
        M->viz_bars[i] += (target - M->viz_bars[i]) * 0.5f;
    }
}

void ms_draw(ms_t *M, gui_gfx_t *g, int cx, int cy, int cw, int ch) {
    g->rect(cx, cy, cw, ch, 255, 255, 255);
    g->str("MAKESPEAKER - PC SPEAKER TRACKER", cx + 10, cy + 8, 0, 0, 0);
    
    int tl_y = cy + 30;
    g->rect(cx, tl_y, cw, 20, 240, 240, 240);
    float total = 0;
    for (int i = 0; i < M->note_count; i++) total += M->notes[i].duration;
    if (total > MS_MAX_TIME) total = MS_MAX_TIME;
    
    int mins = (int)total / 60;
    int secs = (int)total % 60;
    char time_str[16];
    time_str[0] = '0' + mins / 10;
    time_str[1] = '0' + mins % 10;
    time_str[2] = ':';
    time_str[3] = '0' + secs / 10;
    time_str[4] = '0' + secs % 10;
    time_str[5] = 0;
    g->str(time_str, cx + 10, tl_y + 4, 0, 0, 0);
    g->str("/ 5:30", cx + 60, tl_y + 4, 100, 100, 100);
    
    if (total > 0) {
        int prog_w = (int)((M->play_time / total) * (cw - 120));
        g->rect(cx + 110, tl_y + 6, prog_w, 8, 0, 150, 0);
    }
    
    int viz_x = cx + 10;
    int viz_y = cy + 60;
    int viz_w = cw - 20;
    int viz_h = 120;
    g->rect(viz_x, viz_y, viz_w, viz_h, 0, 0, 20);
    
    int bar_w = viz_w / 32;
    for (int i = 0; i < 32; i++) {
        int h = (int)M->viz_bars[i];
        if (h < 2) h = 2;
        int bx = viz_x + i * bar_w;
        int by = viz_y + viz_h - h;
        u8 r = (u8)(h * 2);
        u8 gr = (u8)(255 - h);
        if (r > 255) r = 255;
        if (gr < 0) gr = 0;
        g->rect(bx + 1, by, bar_w - 2, h, r, gr, 50);
    }
    
    int list_y = cy + 200;
    int row_h = 18;
    int visible_rows = (ch - 240) / row_h;
    
    g->str("NOTES:", cx + 10, list_y - 16, 0, 0, 0);
    
    for (int i = 0; i < visible_rows && i + M->scroll_y < M->note_count; i++) {
        int idx = i + M->scroll_y;
        int ry = list_y + i * row_h;
        
        if (idx == M->selected) {
            g->rect(cx + 10, ry, cw - 20, row_h - 2, 200, 220, 255);
        }
        if (idx == M->current_note && M->playing) {
            g->rect(cx + 10, ry, 4, row_h - 2, 0, 200, 0);
        }
        
        char num[8];
        num[0] = '0' + (idx / 100) % 10;
        num[1] = '0' + (idx / 10) % 10;
        num[2] = '0' + idx % 10;
        num[3] = ' ';
        num[4] = 0;
        g->str(num, cx + 16, ry + 2, 100, 100, 100);
        
        char freq_s[16];
        int f = M->notes[idx].freq_hz;
        if (f == 0) {
            freq_s[0] = '_'; freq_s[1] = ' '; freq_s[2] = 'P'; freq_s[3] = 'A'; freq_s[4] = 'U'; freq_s[5] = 'S'; freq_s[6] = 'E'; freq_s[7] = 0;
        } else {
            int p = 0;
            int v = f;
            if (v == 0) freq_s[p++] = '0';
            while (v > 0 && p < 10) { freq_s[p++] = '0' + v % 10; v /= 10; }
            freq_s[p] = 0;
            for (int a = 0, b = p - 1; a < b; a++, b--) {
                char t = freq_s[a]; freq_s[a] = freq_s[b]; freq_s[b] = t;
            }
            freq_s[p++] = ' '; freq_s[p++] = 'H'; freq_s[p++] = 'z'; freq_s[p] = 0;
        }
        g->str(freq_s, cx + 50, ry + 2, 0, 0, 0);
        
        char dur_s[16];
        int d = (int)(M->notes[idx].duration * 10);
        dur_s[0] = '0' + d / 10;
        dur_s[1] = '.';
        dur_s[2] = '0' + d % 10;
        dur_s[3] = 's';
        dur_s[4] = 0;
        g->str(dur_s, cx + 140, ry + 2, 80, 80, 80);
    }
    
    int sb_y = cy + ch - 24;
    g->rect(cx, sb_y, cw, 24, 240, 240, 240);
    
    if (M->input_mode) {
        g->str("INPUT: ", cx + 10, sb_y + 6, 0, 0, 0);
        g->str(M->input_buf, cx + 60, sb_y + 6, 0, 0, 200);
        g->str("_", cx + 60 + 8 * (int)(ms_strlen(M->input_buf)), sb_y + 6, 0, 0, 200);
    } else {
        g->str("^P:PLAY ^A:PAUSE ^M:STOP ^C:ADD ^D:DEL ^B:UNDO ^R:REDO ^S:SAVE", 
               cx + 10, sb_y + 6, 80, 80, 80);
    }
}

int ms_key(ms_t *M, int key, int ctrl) {
    if (key == KEY_ESC) return MS_ACT_QUIT;
    
    if (M->input_mode) {
        if (key == KEY_ENTER) {
            char *space = ms_strchr(M->input_buf, ' ');
            if (!space) space = ms_strchr(M->input_buf, '_');
            
            int freq = 440;
            float dur = 0.5f;
            
            if (space) {
                *space = 0;
                freq = parse_freq(M->input_buf);
                char *d = space + 1;
                dur = 0;
                float mul = 1.0f;
                int after_dot = 0;
                while (*d) {
                    if (*d == '.') { after_dot = 1; mul = 0.1f; }
                    else if (*d >= '0' && *d <= '9') {
                        dur += (*d - '0') * mul;
                        if (after_dot) mul *= 0.1f;
                        else mul = 1.0f;
                    }
                    d++;
                }
                if (dur <= 0) dur = 0.5f;
            } else {
                freq = parse_freq(M->input_buf);
            }
            
            add_note(M, freq, dur);
            M->input_mode = 0;
            M->input_buf[0] = 0;
            return MS_ACT_NONE;
        }
        if (key == KEY_ESC) {
            M->input_mode = 0;
            M->input_buf[0] = 0;
            return MS_ACT_NONE;
        }
        if (key == KEY_BACKSPACE) {
            int len = ms_strlen(M->input_buf);
            if (len > 0) M->input_buf[len - 1] = 0;
            return MS_ACT_NONE;
        }
        if (key >= 32 && key <= 126) {
            int len = ms_strlen(M->input_buf);
            if (len < 60) {
                M->input_buf[len] = (char)key;
                M->input_buf[len + 1] = 0;
            }
            return MS_ACT_NONE;
        }
        return MS_ACT_NONE;
    }
    
    if (ctrl) {
        if (key == 'p' || key == 'P') {
            M->playing = 1;
            return MS_ACT_NONE;
        }
        if (key == 'a' || key == 'A') {
            M->playing = 0;
            sound_beep(0, 0);
            return MS_ACT_NONE;
        }
        if (key == 'm' || key == 'M') {
            M->playing = 0;
            M->play_time = 0;
            M->current_note = 0;
            sound_beep(0, 0);
            return MS_ACT_NONE;
        }
        if (key == 'c' || key == 'C') {
            M->input_mode = 1;
            M->input_buf[0] = 0;
            return MS_ACT_NONE;
        }
        if (key == 'd' || key == 'D') {
            delete_note(M);
            return MS_ACT_NONE;
        }
        if (key == 'b' || key == 'B') {
            undo(M);
            return MS_ACT_NONE;
        }
        if (key == 'r' || key == 'R') {
            redo(M);
            return MS_ACT_NONE;
        }
        if (key == 's' || key == 'S') {
            ms_save(M);
            return MS_ACT_NONE;
        }
    }
    
    if (key == KEY_UP) {
        if (M->selected > 0) M->selected--;
        if (M->selected < M->scroll_y) M->scroll_y = M->selected;
        return MS_ACT_NONE;
    }
    if (key == KEY_DOWN) {
        if (M->selected < M->note_count - 1) M->selected++;
        int visible = 10;
        if (M->selected >= M->scroll_y + visible) M->scroll_y = M->selected - visible + 1;
        return MS_ACT_NONE;
    }
    
    return MS_ACT_NONE;
}
