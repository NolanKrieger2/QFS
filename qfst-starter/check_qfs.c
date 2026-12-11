/*
** check_qfs.c -- Check a QFS-T image for consistency (like fsck)
**
** CSC310 Operating Systems -- QFS-T starter code
** Author:  Nolan Krieger,  Sahana Sathyanarayanan
** Date:    December 6, 2026
**
** Usage:   ./check_qfs <image>
**
** Tests every rule in the spec's "Consistency" section and prints one line
** per problem found, starting with a tag that says which kind it is:
**
**     SUPERBLOCK   a superblock field disagrees with the image size
**     FAT          a FAT entry holds a value it can't hold (bad pointer)
**     DIRECTORY    an invalid or duplicate name, or a damaged unused entry
**     CHAIN        a file's chain is wrong: bad block, free block, loop,
**                  or a length that doesn't match the file's size
**     CROSSLINK    two files' chains share a block
**     LOST         blocks in use that belong to no file ("lost clusters")
**     COUNT        available_blocks or available_direntries is wrong
**
** The last line is "No problems found" or "<n> problem(s) found".
** Exit status: 0 = consistent, 1 = problems found, 2 = couldn't check.
**
** PROVIDED: reading the superblock, FAT, and directory yourself (not
** through qfst_open, which refuses damaged images), choosing a usable
** geometry, report(), the owner[] array, the summary line, and the exit
** status. YOURS: the five TODO sections, one per group of checks.
**
** check_qfs never changes the image: it opens it read-only. It also can't
** use qfst_open() from the library, because qfst_open() refuses images
** whose superblock is damaged -- exactly the images check_qfs must
** examine. So it reads the superblock, FAT, and directory itself.
*/

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qfst.h"

static int problems = 0;

/*
** Report one problem, printf-style, with the tag first. The format
** attribute lets gcc check the arguments as it does for printf.
*/
__attribute__((format(printf, 2, 3)))
static void report(const char *tag, const char *fmt, ...)
{
    va_list ap;
    printf("%s: ", tag);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    problems++;
}

/* Is `b` a legal next-block value: a real block other than block 0? */
static int valid_block(uint32_t b, uint32_t N)
{
    return b >= 1 && b < N;
}

/* Are all `len` bytes at p zero? Used for never-used entries. */
static int all_zero(const void *p, size_t len)
{
    const unsigned char *c = p;
    for (size_t i = 0; i < len; i++)
        if (c[i] != 0)
            return 0;
    return 1;
}

/*
** A printable copy of an entry's name for messages (out: 24 bytes). A
** damaged name can hold any byte, so non-printable ones become '.'.
*/
static void show_name(const qfst_direntry *e, char *out)
{
    qfst_entry_name(e, out);
    for (int i = 0; out[i] != '\0'; i++) {
        unsigned char c = (unsigned char)out[i];
        if (c < 0x20 || c > 0x7E)
            out[i] = '.';
    }
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <image>\n", argv[0]);
        return 2;
    }
    FILE *fp = fopen(argv[1], "rb");
    if (fp == NULL) {
        perror(argv[1]);
        return 2;
    }
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);

    /* ---------------- 1. Superblock ---------------- */
    qfst_superblock sb;
    if (fseek(fp, 0, SEEK_SET) != 0 || fread(&sb, sizeof(sb), 1, fp) != 1 ||
        sb.fs_type != QFST_MAGIC) {
        fprintf(stderr, "Error: %s is not a QFS image\n", argv[1]);
        fclose(fp);
        return 2;
    }
    if (sb.version != QFST_VERSION) {
        fprintf(stderr, "Error: %s is QFS version %u, not 2\n", argv[1],
                sb.version);
        fclose(fp);
        return 2;
    }

    uint16_t eB, eF, eN;                   /* expected from the size */
    int geom_ok = (qfst_geometry(size, &eB, &eF, &eN) == 0);
    /*
    ** TODO (SUPERBLOCK): if !geom_ok, report that the size isn't a legal
    ** QFS-T size; otherwise compare bytes_per_block, fat_blocks, and
    ** total_blocks with eB, eF, and eN. Also check total_direntries.
    */
    if (!geom_ok) {
        report("SUPERBLOCK", "the image is %ld bytes, which isn't a legal "
               "QFS-T size (9,728 bytes to 120 MiB)", size);
    } else {
        /* Every program must agree with the Section 4 formulas. */
        if (sb.bytes_per_block != eB)
            report("SUPERBLOCK", "bytes_per_block is %u, but a %ld-byte "
                   "image uses %u", sb.bytes_per_block, size, eB);
        if (sb.fat_blocks != eF)
            report("SUPERBLOCK", "fat_blocks is %u, but a %ld-byte image "
                   "needs %u", sb.fat_blocks, size, eF);
        if (sb.total_blocks != eN)
            report("SUPERBLOCK", "total_blocks is %u, but a %ld-byte "
                   "image has %u", sb.total_blocks, size, eN);
    }
    if (sb.total_direntries != QFST_NUM_ENTRIES)
        report("SUPERBLOCK", "total_direntries is %u, not %d",
               sb.total_direntries, QFST_NUM_ENTRIES);

    /*
    ** Decide which geometry to check the rest with. Use the superblock's
    ** if it is usable (legal block size, FAT and data fit in the file);
    ** otherwise fall back to the values computed from the image size.
    */
    uint32_t B = sb.bytes_per_block, F = sb.fat_blocks, N = sb.total_blocks;
    int usable = (B == 512 || B == 1024 || B == 2048) && F > 0 && N >= 2 &&
                 N <= F * B / 2 &&
                 QFST_FAT_OFFSET + (long)(F + N) * B <= size;
    if (!usable) {
        if (!geom_ok) {
            printf("%d problem(s) found\n", problems);
            fclose(fp);
            return 1;                       /* nothing more can be checked */
        }
        B = eB;
        F = eF;
        N = eN;
        printf("(checking the rest using the geometry computed from the "
               "image size)\n");
    }

    /* ---------------- 2. FAT values ---------------- */
    uint32_t fat_entries = F * B / 2;
    uint16_t *fat = malloc((size_t)F * B);
    if (fat == NULL || fseek(fp, QFST_FAT_OFFSET, SEEK_SET) != 0 ||
        fread(fat, B, F, fp) != F) {
        fprintf(stderr, "Error: can't read the FAT\n");
        free(fat);
        fclose(fp);
        return 2;
    }

    /*
    ** TODO (FAT): entry 0 must be QFST_FAT_RESERVED; entries 1 .. N-1
    ** must be 0x0000, 0xFFFF, or a valid block (valid_block); entries
    ** N .. fat_entries-1 must all be 0.
    */
    if (fat[0] != QFST_FAT_RESERVED)
        report("FAT", "entry 0 is 0x%04X, not 0xFFFE (block 0 must be "
               "reserved)", fat[0]);

    /* A real block's entry: free, end of chain, or a next-block number. */
    for (uint32_t b = 1; b < N; b++) {
        uint16_t v = fat[b];
        if (v != QFST_FAT_FREE && v != QFST_FAT_END && !valid_block(v, N))
            report("FAT", "entry %u is 0x%04X, which isn't free, end of "
                   "chain, or a block from 1 to %u (bad pointer)",
                   b, v, N - 1);
    }

    /* Entries past the last block describe nothing and must be 0. Report
    ** them once, with how many and the first one, rather than per entry. */
    uint32_t past_bad = 0, past_first = 0;
    for (uint32_t b = N; b < fat_entries; b++)
        if (fat[b] != 0) {
            if (past_bad == 0)
                past_first = b;
            past_bad++;
        }
    if (past_bad > 0)
        report("FAT", "%u entry(ies) past the last block (%u) aren't 0, "
               "starting at entry %u", past_bad, N - 1, past_first);

    /* ---------------- 6. Directory names ---------------- */
    qfst_direntry dir[QFST_NUM_ENTRIES];
    if (fseek(fp, QFST_DIR_OFFSET, SEEK_SET) != 0 ||
        fread(dir, sizeof(qfst_direntry), QFST_NUM_ENTRIES, fp) !=
            QFST_NUM_ENTRIES) {
        fprintf(stderr, "Error: can't read the directory\n");
        free(fat);
        fclose(fp);
        return 2;
    }

    int in_use[QFST_NUM_ENTRIES];
    uint32_t free_entries = 0;
    for (int i = 0; i < QFST_NUM_ENTRIES; i++) {
        const qfst_direntry *e = &dir[i];
        unsigned char first = (unsigned char)e->filename[0];
        in_use[i] = 0;
        if (first == QFST_ENTRY_UNUSED) {
            free_entries++;
            /* TODO (DIRECTORY): is the whole entry 0? */
            if (!all_zero(e, sizeof(*e)))
                report("DIRECTORY", "entry %d is marked never used but "
                       "isn't all zeros", i);
            continue;
        }
        if (first == QFST_ENTRY_DELETED) {
            free_entries++;
            continue;
        }
        in_use[i] = 1;

        /*
        ** TODO (DIRECTORY): report an invalid name (no NUL in the 23
        ** bytes, or !qfst_name_valid) and a name equal to an earlier
        ** in-use entry's. (Above, also report a never-used entry that
        ** isn't all zeros.)
        */
        char shown[24];
        show_name(e, shown);

        /* memchr, not strlen: a damaged name may have no NUL at all. */
        if (memchr(e->filename, '\0', sizeof(e->filename)) == NULL)
            report("DIRECTORY", "entry %d: its name has no NUL in 23 "
                   "bytes (\"%s\")", i, shown);
        else if (!qfst_name_valid(e->filename))
            report("DIRECTORY", "entry %d: \"%s\" isn't a valid name", i,
                   shown);

        /* Duplicate: same 23 bytes as an earlier in-use entry. Report it
        ** once, at the later entry, naming the earlier one. */
        for (int j = 0; j < i; j++)
            if (in_use[j] &&
                strncmp(dir[j].filename, e->filename,
                        sizeof(e->filename)) == 0) {
                report("DIRECTORY", "entries %d and %d are both named "
                       "\"%s\"", j, i, shown);
                break;
            }
    }

    /* ---------------- 3 and 4. Chains and ownership ---------------- */
    /*
    ** owner[b] is the index of the entry whose chain includes block b,
    ** or -1. Walking each chain fills it in; a block that already has a
    ** different owner is cross-linked.
    */
    int *owner = malloc(N * sizeof(int));
    if (owner == NULL) {
        perror("malloc");
        free(fat);
        fclose(fp);
        return 2;
    }
    for (uint32_t b = 0; b < N; b++)
        owner[b] = -1;

    /*
    ** TODO (CHAIN, CROSSLINK): for each in-use entry i, with
    ** n = ceil(file_size / B):
    **   - n == 0: its starting block must be 0xFFFF.
    **   - otherwise walk exactly n steps from starting_block, stopping at
    **     the first problem: a block that isn't valid, a free block, or
    **     one already owned by i (a loop) -> CHAIN; a block owned by
    **     another entry -> CROSSLINK (keep walking); 0xFFFF before step n,
    **     or no 0xFFFF at step n -> CHAIN. Set owner[b] = i as you go.
    */
    /*
    ** seen[b] = the last entry whose walk visited b. It's separate from
    ** owner[] so a loop is still caught while walking through blocks
    ** that belong to another file (cross-linked), whose owner we keep.
    */
    int *seen = malloc(N * sizeof(int));
    if (seen == NULL) {
        perror("malloc");
        free(owner);
        free(fat);
        fclose(fp);
        return 2;
    }
    for (uint32_t b = 0; b < N; b++)
        seen[b] = -1;

    for (int i = 0; i < QFST_NUM_ENTRIES; i++) {
        if (!in_use[i])
            continue;
        const qfst_direntry *e = &dir[i];
        char shown[24];
        show_name(e, shown);

        /*
        ** n = blocks the size needs = ceil(size / B). Written as "whole
        ** blocks, plus one if there's a remainder" instead of the usual
        ** (size + B - 1) / B, because a damaged size near 4 GiB would
        ** overflow that addition.
        */
        uint32_t n = e->file_size / B;
        if (e->file_size % B != 0)
            n++;

        if (n == 0) {
            if (e->starting_block != QFST_NO_BLOCK)
                report("CHAIN", "%s: it's empty, but its starting block is "
                       "%u, not 0xFFFF", shown, e->starting_block);
            continue;
        }

        /* Walk exactly n steps, stopping at the first problem. Every
        ** block number is checked before it's used as an index. */
        uint32_t b = e->starting_block;
        for (uint32_t step = 1; ; step++) {
            if (!valid_block(b, N)) {
                report("CHAIN", "%s: block %u of its chain is %u, which "
                       "isn't a block from 1 to %u", shown, step, b, N - 1);
                break;
            }
            if (fat[b] == QFST_FAT_FREE) {
                report("CHAIN", "%s: its chain reaches block %u, which is "
                       "free", shown, b);
                break;
            }
            if (seen[b] == i) {
                report("CHAIN", "%s: its chain loops back to block %u",
                       shown, b);
                break;
            }
            seen[b] = i;

            /* Ownership: claim the block, or report who already has it
            ** and keep walking (the rest of the chain may be wrong too). */
            if (owner[b] == -1) {
                owner[b] = i;
            } else {
                char other[24];
                show_name(&dir[owner[b]], other);
                report("CROSSLINK", "%s and %s both use block %u", other,
                       shown, b);
            }

            /* Length: 0xFFFF must come at step n exactly. */
            uint16_t next = fat[b];
            if (next == QFST_FAT_END) {
                if (step != n)
                    report("CHAIN", "%s: its chain ends after %u block(s), "
                           "but its size (%u bytes) needs %u", shown, step,
                           e->file_size, n);
                break;
            }
            if (step == n) {
                report("CHAIN", "%s: its chain continues past the %u "
                       "block(s) its size needs", shown, n);
                break;
            }
            b = next;
        }
    }
    free(seen);

    /*
    ** TODO (LOST, COUNT): count the free blocks (FAT entry 0) among 1 ..
    ** N-1, and the in-use blocks whose owner is still -1 (LOST: report
    ** once, with the count). Then compare available_blocks with the free
    ** blocks and available_direntries with free_entries (COUNT).
    */
    /*
    ** One pass over blocks 1 .. N-1:
    **   FAT entry 0          -> the block is free (count it)
    **   nonzero, no owner    -> in use but in no file's chain: lost
    ** Lost blocks are reported once, with the count and the first one.
    */
    uint32_t free_blocks = 0;
    uint32_t lost = 0;
    uint32_t first_lost = 0;
    for (uint32_t b = 1; b < N; b++) {
        if (fat[b] == QFST_FAT_FREE) {
            free_blocks++;
        } else if (owner[b] == -1) {
            if (lost == 0)
                first_lost = b;
            lost++;
        }
    }
    if (lost > 0)
        report("LOST", "%u block(s) are in use but belong to no file "
               "(first: block %u)", lost, first_lost);

    /* The superblock's free counts must match what was actually found. */
    if (sb.available_blocks != free_blocks)
        report("COUNT", "available_blocks is %u, but %u block(s) are free",
               sb.available_blocks, free_blocks);
    if (sb.available_direntries != free_entries)
        report("COUNT", "available_direntries is %u, but %u entry(ies) are "
               "free", sb.available_direntries, free_entries);

    if (problems == 0)
        printf("No problems found\n");
    else
        printf("%d problem(s) found\n", problems);

    free(owner);
    free(fat);
    fclose(fp);
    return problems ? 1 : 0;
}
