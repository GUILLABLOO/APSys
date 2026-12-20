/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
diskmgr - APSys 00.05 */

#include "diskmgr.h"
#include "satasys.h"
#include "fss.h"
#include "asyafs.h"

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef unsigned long long u64;

static volume_t vols[DISKMGR_MAX_VOLUMES];
static int vol_count = 0;
static int inited = 0;
static u8 sec[512];

static void add_volume(int disk, int part, u64 start, u64 sectors, int fs) {
    if (vol_count >= DISKMGR_MAX_VOLUMES) return;
    volume_t *V = &vols[vol_count++];
    V->disk = disk;
    V->part = part;
    V->start = start;
    V->sectors = sectors;
    V->fs = fs;
}

void diskmgr_ensure(void) {
    if (inited) return;
    inited = 1;
    vol_count = 0;

    int n = satasys_init();
    for (int d = 0; d < n; ++d) {
        const sata_port_t *P = satasys_get(d);
        if (!P || !P->present || !P->sectors) continue;
        if (d == 0 && P->kind == 2) {
            if (!asyafs_detect(d, 0)) {
                asyafs_format(d, 0, P->sectors);
            }
            add_volume(d, 0, 0, P->sectors, FS_ASYAFS);
            continue;
        }

        if (!satasys_read(d, 0, 1, sec)) {
            int fs = fss_detect_disk(d, 0);
            if (fs != FS_UNKNOWN) add_volume(d, 0, 0, P->sectors, fs);
            continue;
        }

        int has_mbr = (sec[510] == 0x55 && sec[511] == 0xAA);
        int is_superfloppy = 0;
        if (has_mbr) {
            if (sec[0] == 0xEB || sec[0] == 0xE9) {
                 if (sec[0x52]=='F' && sec[0x53]=='A' && sec[0x54]=='T') {
                     is_superfloppy = 1;
                 }
            }
        } else {
            if (sec[0] == 0xEB || sec[0] == 0xE9) is_superfloppy = 1;
        }

        if (is_superfloppy) {
            int fs = fss_detect_disk(d, 0);
            if (fs != FS_UNKNOWN) add_volume(d, 0, 0, P->sectors, fs);
        } else if (has_mbr) {
            for (int i = 0; i < 4; ++i) {
                u8 *ent = sec + 446 + i * 16;
                u8 type = ent[4];
                if (type == 0) continue;

                u32 lba_start = (u32)ent[8] | ((u32)ent[9]<<8) | ((u32)ent[10]<<16) | ((u32)ent[11]<<24);
                u32 lba_count = (u32)ent[12] | ((u32)ent[13]<<8) | ((u32)ent[14]<<16) | ((u32)ent[15]<<24);

                if (lba_count == 0) continue;

                int fs = FS_UNKNOWN;
                if (type == 0x0B || type == 0x0C) fs = FS_FAT32;
                else if (type == 0x83) fs = FS_EXT2;
                else {
                    fs = fss_detect_disk(d, lba_start);
                }

                if (fs != FS_UNKNOWN) {
                    add_volume(d, i + 1, lba_start, lba_count, fs);
                }
            }
        } else {
            int fs = fss_detect_disk(d, 0);
            if (fs != FS_UNKNOWN) add_volume(d, 0, 0, P->sectors, fs);
        }
    }
}

void diskmgr_redetect(int vol) {
    (void)vol;
    inited = 0;
    diskmgr_ensure();
}

int diskmgr_vol_geom(int vol, int *port, unsigned long *start, unsigned long *sectors) {
    if (vol < 0 || vol >= vol_count) return -1;
    if (port)    *port    = vols[vol].disk;
    if (start)   *start   = (unsigned long)vols[vol].start;
    if (sectors) *sectors = (unsigned long)vols[vol].sectors;
    return 0;
}

int diskmgr_volume_count(void) { return vol_count; }
const volume_t *diskmgr_volume(int i) {
    if (i < 0 || i >= vol_count) return 0;
    return &vols[i];
}
