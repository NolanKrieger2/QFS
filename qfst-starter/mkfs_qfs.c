/*
** mkfs_qfs.c -- Format a disk image as a QFS-T (version 2) file system
**
** CSC310 Operating Systems -- QFS-T starter code
** Author:  Nolan Krieger,  Sahana Sathyanarayanan
** Date:    December 6, 2026
**
** Usage:   ./mkfs_qfs <image> [<label>]
**
** The image file must already exist; it is never created, truncated, or
** resized. For example:
**
**     dd if=/dev/zero of=test.img bs=1M count=1
**     ./mkfs_qfs test.img SAMPLE
**
** Formatting (spec, "Operations") writes exactly three things:
**   1. the superblock,
**   2. 8,160 zero bytes over the directory, and
**   3. the FAT: all zeros (every block free), except entry 0, which is
**      0xFFFE because block 0 is reserved.
** Data blocks aren't touched at all -- unlike version 1, a QFS-T data
** block has no flag byte to reset.
**
** Changes from the version 1 mkfs_qfs: the FAT size and block count come
** from qfst_geometry() (provided), the superblock has version 2 and
** fat_blocks, and step 3 writes the FAT instead of a flag byte in every
** block. Steps 1-3 are the TODO below.
*/

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qfst.h"

/* A label is at most 14 characters and contains no spaces. */
static int label_is_valid(const char *label)
{
    return strlen(label) <= QFST_MAX_LABEL && strchr(label, ' ') == NULL;
}

int main(int argc, char *argv[])
{
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "Usage: %s <image> [<label>]\n", argv[0]);
        return 1;
    }
    const char *label = (argc == 3) ? argv[2] : "";
    if (!label_is_valid(label)) {
        fprintf(stderr, "Error: a label is at most %d characters and has "
                "no spaces\n", QFST_MAX_LABEL);
        return 1;
    }

    /* "rb+": read and write an existing file without truncating it. */
    FILE *fp = fopen(argv[1], "rb+");
    if (fp == NULL) {
        perror(argv[1]);
        return 1;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        perror(argv[1]);
        fclose(fp);
        return 1;
    }
    long size = ftell(fp);

    uint16_t B, F, N;
    int rc = qfst_geometry(size, &B, &F, &N);
    if (rc == -EFBIG) {
        fprintf(stderr, "Error: %s is %ld bytes; a QFS-T image is at most "
                "%ld bytes (120 MiB)\n", argv[1], size, QFST_MAX_IMAGE);
        fclose(fp);
        return 1;
    }
    if (rc < 0) {
        fprintf(stderr, "Error: %s is %ld bytes, too small for a QFS-T "
                "image\n", argv[1], size);
        fclose(fp);
        return 1;
    }

    /*
    ** TODO: format the image (spec, "Operations: Format").
    **   1. Build the superblock: fs_type, total_blocks = N,
    **      available_blocks = N - 1 (block 0 is reserved),
    **      bytes_per_block = B, 255 and 255 directory entries,
    **      version = QFST_VERSION, fat_blocks = F, reserved bytes 0, and
    **      the label (memset the struct to 0 first).
    **   2. Write it at offset 0, then 8,160 zero bytes for the directory.
    **   3. Write the FAT at offset 8192: F * B zero bytes, except that
    **      entry 0 is QFST_FAT_RESERVED (0xFFFE, bytes fe ff).
    **   Don't touch any data block. Close the file and check for errors.
    */

    /*
    ** Step 1: build the superblock. memset first so the reserved bytes
    ** and the unused label bytes are all 0, as the spec requires.
    */
    qfst_superblock sb;
    memset(&sb, 0, sizeof(sb));
    sb.fs_type              = QFST_MAGIC;
    sb.total_blocks         = N;
    sb.available_blocks     = (uint16_t)(N - 1);  /* block 0 is reserved */
    sb.bytes_per_block      = B;
    sb.total_direntries     = QFST_NUM_ENTRIES;
    sb.available_direntries = QFST_NUM_ENTRIES;   /* all never used      */
    sb.version              = QFST_VERSION;
    sb.fat_blocks           = F;
    /* label_is_valid() guaranteed <= 14 chars, so the NUL still fits. */
    strcpy(sb.label, label);

    /*
    ** Step 2: the directory is 8,160 zero bytes (from offset 32 up to the
    ** FAT at 8192). Zero bytes = 255 never-used entries.
    */
    uint8_t empty_directory[QFST_FAT_OFFSET - QFST_DIR_OFFSET];
    memset(empty_directory, 0, sizeof(empty_directory));

    /*
    ** Step 3: the FAT has F * B / 2 two-byte entries. calloc fills them
    ** with 0 (every block free). Then entry 0 becomes 0xFFFE, because
    ** block 0 is reserved and never given to a file.
    */
    uint32_t fat_entries = (uint32_t)F * B / 2;
    uint16_t *fat = calloc(fat_entries, sizeof(uint16_t));
    if (fat == NULL) {
        perror("calloc");
        fclose(fp);
        return 1;
    }
    fat[0] = QFST_FAT_RESERVED;

    /*
    ** Write the three regions in order: superblock at 0, directory at 32
    ** (right after it), FAT at 8192. Data blocks are never touched.
    ** If any write fails we stop and report it.
    */
    int ok = 1;
    if (fseek(fp, 0, SEEK_SET) != 0)
        ok = 0;
    if (ok && fwrite(&sb, sizeof(sb), 1, fp) != 1)
        ok = 0;
    if (ok && fwrite(empty_directory, sizeof(empty_directory), 1, fp) != 1)
        ok = 0;
    if (ok && fseek(fp, QFST_FAT_OFFSET, SEEK_SET) != 0)
        ok = 0;
    if (ok && fwrite(fat, sizeof(uint16_t), fat_entries, fp) != fat_entries)
        ok = 0;
    free(fat);

    /* fclose flushes stdio's buffer to the file, so if it fails the
    ** write didn't really happen and that's an error too. */
    if (fclose(fp) != 0)
        ok = 0;

    if (!ok) {
        fprintf(stderr, "Error: can't write to %s\n", argv[1]);
        return 1;
    }
    return 0;
}
