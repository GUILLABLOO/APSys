/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
power - APSys 00.05 */

#include "power.h"

typedef unsigned char       u8;
typedef unsigned short      u16;
typedef unsigned int        u32;
typedef unsigned long long  u64;

static inline void outb_p(u16 p, u8 v){ asm volatile("outb %0,%1":: "a"(v), "Nd"(p)); }
static inline void outw_p(u16 p,u16 v){ asm volatile("outw %0,%1":: "a"(v), "Nd"(p)); }
static inline u8   inb_p (u16 p){ u8 v; asm volatile("inb %1,%0": "=a"(v): "Nd"(p)); return v; }
static inline u16  inw_p (u16 p){ u16 v; asm volatile("inw %1,%0": "=a"(v): "Nd"(p)); return v; }
static void spin(int n){ for(int i=0;i<n;++i) asm volatile("pause"); }
static void kb_flush(void){
    for(int i=0;i<64;++i){
        if(!(inb_p(0x64) & 1)) break;
        (void)inb_p(0x60);
    }
}

void power_reboot(void){
    asm volatile("cli");
    kb_flush();
    for(int i=0;i<100000;++i){ if(!(inb_p(0x64)&2)) break; }
    outb_p(0x64, 0xFE);
    spin(1000000);
    outb_p(0xCF9, 0x02);
    outb_p(0xCF9, 0x06);
    spin(1000000);

    {
        struct { u16 limit; u32 base; } __attribute__((packed)) null_idt = {0, 0};
        asm volatile("lidt %0" :: "m"(null_idt));
        asm volatile("int $3");
    }
    for(;;) asm volatile("hlt");
}

static u32 rd32(u32 a){ return *(volatile u32*)(unsigned long)a; }
static u8  rd8 (u32 a){ return *(volatile u8 *)(unsigned long)a; }
static u64 rd64(u32 a){ return *(volatile u64*)(unsigned long)a; }

static int sig4(u32 p, char a, char b, char c, char d){
    return rd8(p)==(u8)a && rd8(p+1)==(u8)b && rd8(p+2)==(u8)c && rd8(p+3)==(u8)d;
}
static int sum_ok(u32 p, u32 len){
    u32 s=0; for(u32 i=0;i<len;++i) s += rd8(p+i);
    return (s & 0xFF)==0;
}

static u32 find_rsdp(void){
    u32 ebda = ((u32)(*(volatile u16*)0x40E)) << 4;
    if(ebda >= 0x80000 && ebda < 0xA0000){
        for(u32 p=ebda; p<ebda+1024; p+=16)
            if(sig4(p,'R','S','D',' ') && sig4(p+4,'P','T','R',' ') && sum_ok(p,20))
                return p;
    }
    for(u32 p=0xE0000; p<0x100000; p+=16)
        if(sig4(p,'R','S','D',' ') && sig4(p+4,'P','T','R',' ') && sum_ok(p,20))
            return p;
    return 0;
}

static u32 aml_pkglen_size(u32 p){
    return 1u + (u32)((rd8(p) >> 6) & 3);
}

static u32 aml_num(u32 p, u32 *next){
    u8 op = rd8(p);
    switch(op){
        case 0x00: if(next)*next=p+1; return 0;
        case 0x01: if(next)*next=p+1; return 1;
        case 0x0A: if(next)*next=p+2; return rd8(p+1);
        case 0x0B: if(next)*next=p+3; return (u32)rd8(p+1)|((u32)rd8(p+2)<<8);
        case 0x0C: if(next)*next=p+5; return rd32(p+1);
        case 0xFF: if(next)*next=p+1; return 0xFFFFFFFFu;
        default: break;
    }
    if(op>=0x30 && op<=0x39){ if(next)*next=p+1; return op-0x30; }
    if(next)*next=p+1;
    return 0xFFFFFFFFu;
}

static int find_s5_in(u32 base, u32 len, u16 *slp_typ){
    if(!base || len<40 || len>0x400000) return 0;
    for(u32 i=36; i+16<len; ++i){
        u32 p = base+i;
        if(!sig4(p,'_','S','5','_')) continue;
        u32 q = p+4;
        if(rd8(q) != 0x12) continue;
        u32 lsz  = aml_pkglen_size(q+1);
        u32 body = q+1+lsz;
        if(body >= base+len) continue;
        u8 count = rd8(body);
        if(count<1 || count>8) continue;
        u32 nx=0;
        u32 v = aml_num(body+1,&nx);
        if(v>7) continue;
        *slp_typ = (u16)((v & 7) << 10);
        return 1;
    }
    return 0;
}

static u32 acpi_find_table(u32 rsdt, u32 xsdt, char a,char b,char c,char d){
    if(xsdt){
        u32 len = rd32(xsdt+4);
        if(len>=36 && len<=4096 && sum_ok(xsdt,len)){
            for(u32 off=36; off+8<=len; off+=8){
                u32 t = (u32)rd64(xsdt+off);
                if(t && sig4(t,a,b,c,d)) return t;
            }
        }
    }
    if(rsdt){
        u32 len = rd32(rsdt+4);
        if(len>=36 && len<=4096 && sum_ok(rsdt,len)){
            for(u32 off=36; off+4<=len; off+=4){
                u32 t = rd32(rsdt+off);
                if(t && sig4(t,a,b,c,d)) return t;
            }
        }
    }
    return 0;
}

static int acpi_scan_s5(u32 rsdt, u32 xsdt, u32 dsdt, u16 *slp_typ){
    if(dsdt && find_s5_in(dsdt, rd32(dsdt+4), slp_typ)) return 1;
    if(xsdt){
        u32 len = rd32(xsdt+4);
        if(len>=36 && len<=4096){
            for(u32 off=36; off+8<=len; off+=8){
                u32 t=(u32)rd64(xsdt+off);
                if(t && sig4(t,'S','S','D','T') && find_s5_in(t,rd32(t+4),slp_typ)) return 1;
            }
        }
    }
    if(rsdt){
        u32 len = rd32(rsdt+4);
        if(len>=36 && len<=4096){
            for(u32 off=36; off+4<=len; off+=4){
                u32 t=rd32(rsdt+off);
                if(t && sig4(t,'S','S','D','T') && find_s5_in(t,rd32(t+4),slp_typ)) return 1;
            }
        }
    }
    return 0;
}

typedef struct {
    u16 pm1a_cnt, pm1b_cnt;
    u16 pm1a_evt, pm1b_evt;
    u16 gpe0_blk;
    u32 gpe0_len;
    u16 slp_typ, slp_en;
    int found_s5;
} acpi_pw_t;

static acpi_pw_t AP;

static int acpi_collect(void){
    for(unsigned i=0;i<sizeof(AP);++i) ((u8*)&AP)[i]=0;

    u32 rsdp = find_rsdp();
    if(!rsdp) return 0;

    u32 rsdt = rd32(rsdp+16);
    u32 xsdt = 0;
    if(rd8(rsdp+15) >= 2) xsdt = (u32)rd64(rsdp+24);

    u32 fadt = acpi_find_table(rsdt,xsdt,'F','A','C','P');
    if(!fadt) return 0;

    u32 flen = rd32(fadt+4);
    if(flen<116 || flen>4096 || !sum_ok(fadt,flen)) return 0;

    AP.pm1a_evt = (u16)rd32(fadt+56);
    AP.pm1b_evt = (u16)rd32(fadt+60);
    AP.pm1a_cnt = (u16)rd32(fadt+64);
    AP.pm1b_cnt = (u16)rd32(fadt+68);
    AP.gpe0_blk = (u16)rd32(fadt+96);
    AP.gpe0_len = rd8(fadt+92);
    AP.slp_en   = (1u<<13);

    u32 dsdt = rd32(fadt+40);
    if(!dsdt && flen>=148) dsdt = (u32)rd64(fadt+140);

    AP.found_s5 = acpi_scan_s5(rsdt,xsdt,dsdt,&AP.slp_typ);
    if(!AP.found_s5) AP.slp_typ = (5u<<10);

    return AP.pm1a_cnt != 0;
}

static void acpi_enable_if_needed(void){
    u32 rsdp = find_rsdp();
    if(!rsdp) return;
    u32 rsdt = rd32(rsdp+16);
    u32 xsdt = 0;
    if(rd8(rsdp+15)>=2) xsdt = (u32)rd64(rsdp+24);
    u32 fadt = acpi_find_table(rsdt,xsdt,'F','A','C','P');
    if(!fadt) return;

    u32 smi = rd32(fadt+48);
    u8  en  = rd8(fadt+52);
    if(!smi || !en) return;
    if(AP.pm1a_cnt && (inw_p(AP.pm1a_cnt)&1)) return;

    for(int t=0;t<3;++t){
        outb_p((u16)smi, en);
        for(int i=0;i<5000000;++i){
            if(AP.pm1a_cnt && (inw_p(AP.pm1a_cnt)&1)) return;
            asm volatile("pause");
        }
    }
}

static void acpi_do_s5(void){
    if(!AP.pm1a_cnt) return;

    if(AP.gpe0_blk && AP.gpe0_len)
        for(u32 k=0;k<AP.gpe0_len;k+=2) outw_p((u16)(AP.gpe0_blk+k),0x0000);
    if(AP.pm1a_evt) outw_p(AP.pm1a_evt,0xFFFF);
    if(AP.pm1b_evt) outw_p(AP.pm1b_evt,0xFFFF);
    outw_p(AP.pm1a_cnt,0x8000);

    u16 order[8]; int n=0;
    u16 first = (u16)(AP.slp_typ & 0x1C00);
    order[n++] = first;
    for(int t=0;t<8;++t){
        u16 v=(u16)(t<<10);
        if(v!=first) order[n++]=v;
    }

    for(int i=0;i<n;++i){
        u16 typ = order[i];
        u16 v   = (u16)(typ | AP.slp_en);

        outw_p(AP.pm1a_cnt, v);
        if(AP.pm1b_cnt) outw_p(AP.pm1b_cnt, v);
        spin(1500000);

        outw_p(AP.pm1a_cnt, typ);
        if(AP.pm1b_cnt) outw_p(AP.pm1b_cnt, typ);
        spin(50000);
        outw_p(AP.pm1a_cnt, v);
        if(AP.pm1b_cnt) outw_p(AP.pm1b_cnt, v);
        spin(1500000);
    }
}

void power_shutdown(void){
    asm volatile("cli");

    if(acpi_collect()){
        acpi_enable_if_needed();
        acpi_do_s5();
    }

    outw_p(0x604, 0x2000);
    outw_p(0xB004,0x3400);
    outw_p(0x4004,0x3400);
    spin(2000000);

    outb_p(0xB2,0x05);
    outb_p(0xB3,0x01);
    spin(2000000);

    for(;;){ asm volatile("cli; hlt"); }
}
