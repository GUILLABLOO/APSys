/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
asyafs - APSys 00.05 */
/* ООООООООЧЕНЬ ПРИКОЛЬНАЯ ФС - RAM :) */

#include "asyafs.h"
#include "satasys.h"

typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;

static u8 sec[512];

/* чтение суперблока */
static int read_super(int disk, u64 start, asyafs_super_t *sb) {
    if (!satasys_read(disk, start, 1, sec)) return 0;
    u8 *p = (u8*)sb;
    for(int i=0; i<sizeof(asyafs_super_t); i++) p[i] = sec[i];
    return (sb->magic == ASYAFS_MAGIC);
}

/* запись суперблока */
static int write_super(int disk, u64 start, const asyafs_super_t *sb) {
    for(int i=0; i<512; i++) sec[i] = 0;
    u8 *p = (u8*)sb;
    for(int i=0; i<sizeof(asyafs_super_t); i++) sec[i] = p[i];
    return satasys_write(disk, start, 1, sec);
}

#define INODE_TABLE_BLOCKS 4

static int read_inodes(int disk, u64 start, asyafs_inode_t *inodes, int count) {
    u64 lba = start + 1;
    int blocks_needed = (count * sizeof(asyafs_inode_t) + 511) / 512;
    if (blocks_needed > INODE_TABLE_BLOCKS) blocks_needed = INODE_TABLE_BLOCKS;
    
    /* читаем по блокам! */
    for(int b=0; b<blocks_needed; b++) {
        if (!satasys_read(disk, lba + b, 1, sec)) return 0;
        int offset = b * 512;
        int to_copy = 512;
        if (offset + to_copy > count * sizeof(asyafs_inode_t)) 
            to_copy = count * sizeof(asyafs_inode_t) - offset;
        
        u8 *dst = (u8*)inodes + offset;
        for(int i=0; i<to_copy; i++) dst[i] = sec[i];
    }
    return 1;
}

static int write_inodes(int disk, u64 start, const asyafs_inode_t *inodes, int count) {
    u64 lba = start + 1;
    int blocks_needed = (count * sizeof(asyafs_inode_t) + 511) / 512;
    if (blocks_needed > INODE_TABLE_BLOCKS) blocks_needed = INODE_TABLE_BLOCKS;

    for(int b=0; b<blocks_needed; b++) {
        for(int i=0; i<512; i++) sec[i] = 0;
        int offset = b * 512;
        int to_copy = 512;
        if (offset + to_copy > count * sizeof(asyafs_inode_t)) 
            to_copy = count * sizeof(asyafs_inode_t) - offset;
            
        u8 *src = (u8*)inodes + offset;
        for(int i=0; i<to_copy; i++) sec[i] = src[i];
        
        if (!satasys_write(disk, lba + b, 1, sec)) return 0;
    }
    return 1;
}

int asyafs_detect(int disk, u64 start) {
    asyafs_super_t sb;
    if (read_super(disk, start, &sb)) return FS_ASYAFS;
    return 0;
}

int asyafs_format(int disk, u64 start, u64 sectors) {
    asyafs_super_t sb;
    sb.magic = ASYAFS_MAGIC;
    sb.total_blocks = (u32)sectors;
    sb.free_blocks = (u32)sectors - 1 - INODE_TABLE_BLOCKS;
    sb.file_count = 0;
    sb.next_free_block = 1 + INODE_TABLE_BLOCKS;
    
    if (!write_super(disk, start, &sb)) return 0;
    
    /* ЧИСТИИИИИИИИИИМ */
    asyafs_inode_t inodes[ASYAFS_MAX_FILES];
    for(int i=0; i<ASYAFS_MAX_FILES; i++) {
        inodes[i].used = 0;
        inodes[i].name[0] = 0;
    }
    return write_inodes(disk, start, inodes, ASYAFS_MAX_FILES);
}

/* поиски */
static int find_file(int disk, u64 start, const char *name, asyafs_inode_t *out) {
    asyafs_inode_t inodes[ASYAFS_MAX_FILES];
    if (!read_inodes(disk, start, inodes, ASYAFS_MAX_FILES)) return -1;
    
    for(int i=0; i<ASYAFS_MAX_FILES; i++) {
        if (inodes[i].used) {
            int match = 1;
            for(int k=0; k<ASYAFS_NAME_LEN; k++) {
                if (inodes[i].name[k] != name[k]) { match = 0; break; }
                if (name[k] == 0) break;
            }
            if (match) {
                if (out) *out = inodes[i];
                return i;
            }
        }
    }
    return -1;
}

long asyafs_read_file(int disk, u64 start, const char *name, u8 *buf, unsigned long max) {
    asyafs_inode_t ino;
    int idx = find_file(disk, start, name, &ino);
    if (idx < 0) return -1;
    
    unsigned long to_read = ino.size_bytes;
    if (to_read > max) to_read = max;
    
    u64 lba = start + ino.start_block;
    unsigned long done = 0;
    
    while (done < to_read) {
        unsigned long chunk = to_read - done;
        if (chunk > 512) chunk = 512;
        
        if (!satasys_read(disk, lba, 1, sec)) return (long)done;
        
        for(unsigned long i=0; i<chunk; i++) buf[done+i] = sec[i];
        done += chunk;
        lba++;
    }
    return (long)done;
}

int asyafs_write_file(int disk, u64 start, const char *name, const u8 *data, unsigned long len) {
    asyafs_super_t sb;
    if (!read_super(disk, start, &sb)) return 0;
    
    asyafs_inode_t inodes[ASYAFS_MAX_FILES];
    if (!read_inodes(disk, start, inodes, ASYAFS_MAX_FILES)) return 0;
    
    int idx = -1;
    for(int i=0; i<ASYAFS_MAX_FILES; i++) {
        if (inodes[i].used) {
            int match = 1;
            for(int k=0; k<ASYAFS_NAME_LEN; k++) {
                if (inodes[i].name[k] != name[k]) { match = 0; break; }
                if (name[k] == 0) break;
            }
            if (match) { idx = i; break; }
        }
    }
    
    if (idx < 0) {
        for(int i=0; i<ASYAFS_MAX_FILES; i++) {
            if (!inodes[i].used) { idx = i; break; }
        }
        if (idx < 0) return 0;
        
        for(int k=0; k<ASYAFS_NAME_LEN; k++) {
            inodes[idx].name[k] = name[k];
            if (name[k] == 0) break;
        }
        inodes[idx].used = 1;
        inodes[idx].is_dir = 0;
        inodes[idx].ctime = 0;
        
        unsigned long blocks_needed = (len + 511) / 512;
        if (sb.next_free_block + blocks_needed > sb.total_blocks) return 0;
        
        inodes[idx].start_block = sb.next_free_block;
        sb.next_free_block += (u32)blocks_needed;
        sb.free_blocks -= (u32)blocks_needed;
        sb.file_count++;
    } else {
        unsigned long blocks_needed = (len + 511) / 512;
        unsigned long old_blocks = (inodes[idx].size_bytes + 511) / 512;
        
        if (blocks_needed > old_blocks) {
            if (sb.next_free_block + (blocks_needed - old_blocks) > sb.total_blocks) return 0;
            
            inodes[idx].start_block = sb.next_free_block;
            sb.next_free_block += (u32)(blocks_needed - old_blocks);
            sb.free_blocks -= (u32)(blocks_needed - old_blocks);
        }
    }
    
    inodes[idx].size_bytes = (u32)len;
    
    /* ПИИИИИИИИШЕЕЕЕЕЕЕЕМ */
    u64 lba = start + inodes[idx].start_block;
    unsigned long done = 0;
    while (done < len) {
        unsigned long chunk = len - done;
        if (chunk > 512) chunk = 512;
        
        for(unsigned long i=0; i<512; i++) sec[i] = 0;
        for(unsigned long i=0; i<chunk; i++) sec[i] = data[done+i];
        
        if (!satasys_write(disk, lba, 1, sec)) return 0;
        done += chunk;
        lba++;
    }
    
    if (!write_inodes(disk, start, inodes, ASYAFS_MAX_FILES)) return 0;
    if (!write_super(disk, start, &sb)) return 0;
    
    return 1;
}

int asyafs_list(int disk, u64 start, char names[][ASYAFS_NAME_LEN], int max) {
    asyafs_inode_t inodes[ASYAFS_MAX_FILES];
    if (!read_inodes(disk, start, inodes, ASYAFS_MAX_FILES)) return 0;
    
    int count = 0;
    for(int i=0; i<ASYAFS_MAX_FILES && count<max; i++) {
        if (inodes[i].used) {
            for(int k=0; k<ASYAFS_NAME_LEN; k++) names[count][k] = inodes[i].name[k];
            count++;
        }
    }
    return count;
}
