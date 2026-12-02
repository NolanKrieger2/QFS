/*
** where.c -- Which part of a QFS-T image is at this byte offset?
** Week 14, slide "Which Bytes Changed?"
**
** Usage:  ./where <image> <offset> [<offset> ...]
**    or:  cmp -l before.img after.img | ./where after.img -
**
** Reads B and F from the image's superblock, then names the region of
** each offset: the superblock field, directory entry i and field, FAT
** entry b, or data block b and the byte within it. With "-", it reads
** offsets from cmp -l, which prints them counting from 1.
*/
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long B, F, D;

static void where(long off)
{
    static const char *sb_field[32] = {
        "fs_type", "total_blocks", "total_blocks", "available_blocks",
        "available_blocks", "bytes_per_block", "bytes_per_block",
        "total_direntries", "available_direntries", "version",
        "fat_blocks", "fat_blocks" };
    printf("%8ld  ", off);
    if (off < 32) {
        printf("superblock: %s\n", off < 12 ? sb_field[off]
               : off < 17 ? "reserved" : "label");
    } else if (off < 8192) {
        long i = (off - 32) / 32, f = (off - 32) % 32;
        const char *field = f < 23 ? "filename" : f == 23 ? "permissions"
            : f == 24 ? "owner_id" : f == 25 ? "group_id"
            : f < 28 ? "starting_block" : "file_size";
        printf("directory entry %ld: %s (byte %ld)\n", i, field, f);
    } else if (off < D) {
        printf("FAT entry %ld (%s byte)\n", (off - 8192) / 2,
               (off - 8192) % 2 ? "high" : "low");
    } else {
        printf("data block %ld, byte %ld\n", (off - D) / B, (off - D) % B);
    }
}

int main(int argc, char *argv[])
{
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <image> <offset>... | -\n", argv[0]);
        return 1;
    }
    FILE *fp = fopen(argv[1], "rb");
    uint8_t sb[32];
    if (fp == NULL || fread(sb, 1, 32, fp) != 32) {
        perror(argv[1]);
        return 1;
    }
    fclose(fp);
    B = sb[5] | (sb[6] << 8);            /* little-endian fields */
    F = sb[10] | (sb[11] << 8);
    D = 8192 + F * B;

    if (strcmp(argv[2], "-") == 0) {     /* lines from cmp -l */
        long off;
        int a, b;
        while (scanf("%ld %o %o", &off, &a, &b) == 3)
            where(off - 1);              /* cmp counts from 1 */
    } else {
        for (int i = 2; i < argc; i++)
            where(strtol(argv[i], NULL, 0));
    }
    return 0;
}
