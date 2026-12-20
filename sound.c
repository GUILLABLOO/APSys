/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
sound - APSys 00.01 */

#include "sound.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

static inline void outb(u16 p, u8 v) { asm volatile("outb %0,%1" :: "a"(v), "Nd"(p)); }
static inline u8 inb(u16 p) { u8 r; asm volatile("inb %1,%0" : "=a"(r) : "Nd"(p)); return r; }

static u32 tsc_per_ms = 2000000;

static void calibrate_tsc(void) {
    u8 old = inb(0x61);
    outb(0x43, 0xB0); outb(0x42, 0x9C); outb(0x42, 0x2E);
    outb(0x61, (u8)((old & 0xFD) | 0x01));

    u32 lo, hi;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    u64 t0 = ((u64)hi << 32) | lo;

    for (int i = 0; i < 50000000; i++) {
        if (inb(0x61) & 0x20) break;
    }

    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    u64 t1 = ((u64)hi << 32) | lo;
    outb(0x61, old);

    u64 delta = t1 - t0;
    if (delta > 100000 && delta < 20000000) {
        tsc_per_ms = (u32)(delta / 10);
    }
}

static void sleep_ms(u32 ms) {
    u32 lo, hi;
    asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
    u64 start = ((u64)hi << 32) | lo;
    u64 target = (u64)ms * tsc_per_ms;
    while (1) {
        asm volatile("rdtsc" : "=a"(lo), "=d"(hi));
        u64 now = ((u64)hi << 32) | lo;
        if (now - start >= target) break;
        asm volatile("pause");
    }
}

static void speaker_on(u32 freq_hz) {
    if (freq_hz == 0) return;
    u32 divisor = 1193180 / freq_hz;
    if (divisor > 65535) divisor = 65535;
    if (divisor < 1) divisor = 1;

    outb(0x43, 0xB6);
    outb(0x42, (u8)(divisor & 0xFF));
    outb(0x42, (u8)((divisor >> 8) & 0xFF));

    u8 tmp = inb(0x61);
    outb(0x61, tmp | 0x03);
}

static void speaker_off(void) {
    u8 tmp = inb(0x61);
    outb(0x61, tmp & 0xFC);
}

void sound_init(void) {
    calibrate_tsc();
}

void sound_beep(u32 freq_hz, u32 ms) {
    if (freq_hz == 0) {
        sleep_ms(ms);
        return;
    }
    speaker_on(freq_hz);
    sleep_ms(ms);
    speaker_off();
}

void sound_boot_chime(void) {
    sound_beep(1000, 100);
    sound_beep(1500, 100);
    sound_beep(1000, 100);
}

void sound_error_beep(void) {
    sound_beep(200, 300);
}
