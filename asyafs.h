/* SPDX-License-Identifier: GPL-3.0-or-later
Copyright (c) 2026 GUILLABLOO
asyafs - APSys 00.05 */

#ifndef ASYAFS_H
#define ASYAFS_H

#define FS_ASYAFS 4

#define ASYAFS_MAGIC 0x41535941
#define ASYAFS_MAX_FILES 64
#define ASYAFS_NAME_LEN 32
#define ASYAFS_BLOCK_SIZE 512

typedef struct {
    unsigned int magic;
    unsigned int total_blocks;
    unsigned int free_blocks;
    unsigned int file_count;
    unsigned int next_free_block;
} asyafs_super_t;

typedef struct {
    char name[ASYAFS_NAME_LEN];
    unsigned int start_block;
    unsigned int size_bytes;
    unsigned int is_dir;
    unsigned int used;
    unsigned int ctime;
} asyafs_inode_t;

int  asyafs_detect(int disk, unsigned long long start);
int  asyafs_format(int disk, unsigned long long start, unsigned long long sectors);
long asyafs_read_file(int disk, unsigned long long start, const char *name, unsigned char *buf, unsigned long max);
int  asyafs_write_file(int disk, unsigned long long start, const char *name, const unsigned char *data, unsigned long len);
int  asyafs_list(int disk, unsigned long long start, char names[][ASYAFS_NAME_LEN], int max);

#endif
