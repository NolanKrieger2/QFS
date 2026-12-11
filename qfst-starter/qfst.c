/*
** qfst.c -- The QFS-T core library
**
** CSC310 Operating Systems -- QFS-T (QFS version 2) starter code
** Author:  Nolan Krieger
** Date:    December 6, 2026
**
** See qfst.h for what each function does. The comments here explain how.
**
** PART 1 (provided, complete): geometry, names, opening and closing an
** image, loading and writing back the FAT, reading and writing directory
** entries and blocks, and finding a file by name.
**
** PART 2 (yours): the five functions at the end of this file, marked
** TODO. Each comment says what the function must do and which spec
** section defines it.
** Section names in comments ("spec, Undelete") refer to the QFS-T
** specification.
*/

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "qfst.h"

/* ------------------------------------------------------------------ */
/* Geometry and small helpers                                          */
/* ------------------------------------------------------------------ */

int qfst_geometry(long size, uint16_t *B, uint16_t *F, uint16_t *N)
{
    uint16_t bs;
    if (size <= 31457280L)           /* up to 30 MiB  */
        bs = 512;
    else if (size <= 62914560L)      /* up to 60 MiB  */
        bs = 1024;
    else if (size <= QFST_MAX_IMAGE) /* up to 120 MiB */
        bs = 2048;
    else
        return -EFBIG;

    if (size < QFST_FAT_OFFSET)
        return -EINVAL;

    /*
    ** A = whole blocks after the first 8,192 bytes.
    ** F = ceil(2A / (B + 2)): each data block costs B bytes plus a
    **     2-byte FAT entry, so the FAT's share of the space is 2/(B+2).
    **     (x + d - 1) / d is integer division rounded up.
    ** N = A - F data blocks.
    */
    long A = (size - QFST_FAT_OFFSET) / bs;
    long fat = (2 * A + (bs + 2) - 1) / (bs + 2);
    long n = A - fat;
    if (n < 2)                       /* block 0 plus at least one more */
        return -EINVAL;

    *B = bs;
    *F = (uint16_t)fat;
    *N = (uint16_t)n;
    return 0;
}

uint32_t qfst_blocks_needed(const qfst *fs, uint32_t size)
{
    uint32_t B = fs->sb.bytes_per_block;
    return (size + B - 1) / B;
}

long qfst_block_offset(const qfst *fs, uint16_t b)
{
    return fs->data_offset + (long)b * fs->sb.bytes_per_block;
}

int qfst_name_valid(const char *name)
{
    size_t len = strlen(name);
    if (len < 1 || len > QFST_MAX_NAME)
        return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x21 || c > 0x7E || c == '/')
            return 0;
    }
    return 1;
}

void qfst_entry_name(const qfst_direntry *e, char *out)
{
    memcpy(out, e->filename, sizeof(e->filename));
    out[sizeof(e->filename)] = '\0';    /* in case the entry has no NUL */
    if ((unsigned char)out[0] == QFST_ENTRY_DELETED)
        out[0] = '?';
}

int qfst_entry_in_use(const qfst_direntry *e)
{
    unsigned char first = (unsigned char)e->filename[0];
    return first != QFST_ENTRY_UNUSED && first != QFST_ENTRY_DELETED;
}

const char *qfst_strerror(int rc)
{
    switch (rc) {
    case -EMEDIUMTYPE:
        return "not a QFS image";
    case -EPROTONOSUPPORT:
        return "not a QFS-T (version 2) image";
    case -EUCLEAN:
        return "the image is damaged (run check_qfs)";
    case -ENOSYS:
        return "not implemented yet (a TODO in qfst.c)";
    default:
        return strerror(-rc);
    }
}

/* ------------------------------------------------------------------ */
/* Opening and closing                                                 */
/* ------------------------------------------------------------------ */

int qfst_open(qfst *fs, const char *path, int writable)
{
    memset(fs, 0, sizeof(*fs));
    fs->writable = writable;
    fs->fp = fopen(path, writable ? "rb+" : "rb");
    if (fs->fp == NULL)
        return -errno;

    /* Find the image size, then read the superblock. */
    if (fseek(fs->fp, 0, SEEK_END) != 0)
        goto io_error;
    long size = ftell(fs->fp);
    if (fseek(fs->fp, 0, SEEK_SET) != 0 ||
        fread(&fs->sb, sizeof(fs->sb), 1, fs->fp) != 1) {
        fclose(fs->fp);
        fs->fp = NULL;
        return -EMEDIUMTYPE;        /* too short to be a QFS image */
    }

    if (fs->sb.fs_type != QFST_MAGIC) {
        fclose(fs->fp);
        fs->fp = NULL;
        return -EMEDIUMTYPE;
    }
    if (fs->sb.version != QFST_VERSION) {
        fclose(fs->fp);
        fs->fp = NULL;
        return -EPROTONOSUPPORT;
    }

    /*
    ** Check just enough that the arrays and offsets below are safe: a
    ** legal block size, a FAT that fits in the file and has an entry for
    ** every block, and a data region that fits in the file. A damaged
    ** image that fails these can't be used at all; check_qfs reports
    ** the details.
    */
    uint32_t B = fs->sb.bytes_per_block;
    uint32_t F = fs->sb.fat_blocks;
    uint32_t N = fs->sb.total_blocks;
    if ((B != 512 && B != 1024 && B != 2048) || F == 0 || N < 2)
        goto damaged;
    fs->fat_entries = F * B / 2;
    fs->data_offset = QFST_FAT_OFFSET + (long)F * B;
    if (N > fs->fat_entries || fs->data_offset + (long)N * B > size)
        goto damaged;

    /*
    ** Load the whole FAT. Entries are little-endian on disk, and the
    ** course VMs are little-endian, so fread() gives the right values.
    */
    fs->fat = malloc((size_t)F * B);
    if (fs->fat == NULL) {
        fclose(fs->fp);
        fs->fp = NULL;
        return -ENOMEM;
    }
    if (fseek(fs->fp, QFST_FAT_OFFSET, SEEK_SET) != 0 ||
        fread(fs->fat, B, F, fs->fp) != F)
        goto io_error;
    return 0;

damaged:
    fclose(fs->fp);
    fs->fp = NULL;
    return -EUCLEAN;
io_error:
    free(fs->fat);
    fs->fat = NULL;
    fclose(fs->fp);
    fs->fp = NULL;
    return -EIO;
}

int qfst_sync(qfst *fs)
{
    if (!fs->dirty || !fs->writable)
        return 0;
    uint32_t B = fs->sb.bytes_per_block;
    uint32_t F = fs->sb.fat_blocks;
    /*
    ** FAT first, then the superblock, then fflush() so the bytes reach
    ** the image file (the kernel) rather than sitting in stdio's buffer.
    */
    if (fseek(fs->fp, QFST_FAT_OFFSET, SEEK_SET) != 0 ||
        fwrite(fs->fat, B, F, fs->fp) != F ||
        fseek(fs->fp, 0, SEEK_SET) != 0 ||
        fwrite(&fs->sb, sizeof(fs->sb), 1, fs->fp) != 1 ||
        fflush(fs->fp) != 0)
        return -EIO;
    fs->dirty = 0;
    return 0;
}

int qfst_close(qfst *fs)
{
    if (fs->fp == NULL)
        return 0;
    int rc = qfst_sync(fs);
    if (fclose(fs->fp) != 0 && rc == 0)
        rc = -EIO;
    free(fs->fat);
    fs->fat = NULL;
    fs->fp = NULL;
    return rc;
}

/* ------------------------------------------------------------------ */
/* Directory entries and blocks                                        */
/* ------------------------------------------------------------------ */

int qfst_read_entry(qfst *fs, int i, qfst_direntry *e)
{
    long off = QFST_DIR_OFFSET + (long)i * sizeof(*e);
    if (fseek(fs->fp, off, SEEK_SET) != 0 ||
        fread(e, sizeof(*e), 1, fs->fp) != 1)
        return -EIO;
    return 0;
}

int qfst_write_entry(qfst *fs, int i, const qfst_direntry *e)
{
    long off = QFST_DIR_OFFSET + (long)i * sizeof(*e);
    if (fseek(fs->fp, off, SEEK_SET) != 0 ||
        fwrite(e, sizeof(*e), 1, fs->fp) != 1)
        return -EIO;
    return 0;
}

int qfst_find(qfst *fs, const char *name, qfst_direntry *e)
{
    for (int i = 0; i < QFST_NUM_ENTRIES; i++) {
        int rc = qfst_read_entry(fs, i, e);
        if (rc < 0)
            return rc;
        /*
        ** Only in-use entries can match. strncmp with the field size
        ** can't run past the end of a damaged entry with no NUL.
        */
        if (qfst_entry_in_use(e) &&
            strncmp(e->filename, name, sizeof(e->filename)) == 0)
            return i;
    }
    return -ENOENT;
}

int qfst_read_block(qfst *fs, uint16_t b, uint8_t *buf, uint32_t len)
{
    if (b >= fs->sb.total_blocks || len > fs->sb.bytes_per_block)
        return -EUCLEAN;
    if (fseek(fs->fp, qfst_block_offset(fs, b), SEEK_SET) != 0 ||
        fread(buf, 1, len, fs->fp) != len)
        return -EIO;
    return 0;
}

int qfst_write_block(qfst *fs, uint16_t b, const uint8_t *buf, uint32_t len)
{
    if (b == 0 || b >= fs->sb.total_blocks ||
        len > fs->sb.bytes_per_block)
        return -EUCLEAN;
    if (fseek(fs->fp, qfst_block_offset(fs, b), SEEK_SET) != 0 ||
        fwrite(buf, 1, len, fs->fp) != len)
        return -EIO;
    return 0;
}

/* ================================================================== */
/* PART 2: YOUR WORK                                                   */
/* ================================================================== */
/*
** Write these five functions. read_file, write_file, delete_file, and
** undelete_file already call them, so each program starts working as soon
** as the function it needs is done. Useful pieces from Part 1:
**   fs->fat[b]                 the FAT entry of block b (in memory)
**   fs->sb                     the superblock (in memory)
**   fs->dirty = 1              "the FAT or superblock changed": qfst_sync
**                              and qfst_close write them back only if set
**   qfst_sync(fs)              write the FAT and superblock now
**   qfst_blocks_needed(fs, s)  ceil(s / B)
**   qfst_read_block / qfst_write_block / qfst_read_entry /
**   qfst_write_entry / qfst_find / qfst_name_valid / qfst_entry_in_use
** Return negative errno values exactly as qfst.h describes.
*/

/*
** TODO: qfst_chain (spec "Storing a File"; used by read_file and
** delete_file, and the model for check_qfs).
** Starting at e->starting_block, follow the FAT for exactly
** n = ceil(file_size / B) blocks and store their numbers in a malloc'd
** array. Check every step and return -EUCLEAN if:
**   - a block number is 0 (reserved) or >= total_blocks,
**   - a block's FAT entry is 0x0000 (free),
**   - a block is visited twice (a loop), or
**   - 0xFFFF appears before the last block, or the last block's entry
**     isn't 0xFFFF.
** An empty file has n = 0: still malloc at least 1 entry so the caller
** can always free() it.
*/
int qfst_chain(qfst *fs, const qfst_direntry *e, uint16_t **blocks,
               uint32_t *n)
{
    uint32_t N = fs->sb.total_blocks;
    uint32_t count = qfst_blocks_needed(fs, e->file_size);

    *blocks = NULL;
    *n = 0;

    /* Always allocate at least one slot (even for an empty file) so the
    ** caller can always free() the list. */
    uint32_t slots = count;
    if (slots == 0)
        slots = 1;
    uint16_t *list = malloc(slots * sizeof(uint16_t));
    if (list == NULL)
        return -ENOMEM;

    /* An empty file has no blocks, and its start must be 0xFFFF. */
    if (count == 0) {
        if (e->starting_block != QFST_NO_BLOCK) {
            free(list);
            return -EUCLEAN;
        }
        *blocks = list;
        return 0;
    }

    /*
    ** seen[b] marks blocks already on this chain, so a loop is caught the
    ** first time a block comes around again. One byte per block.
    */
    uint8_t *seen = calloc(N, 1);
    if (seen == NULL) {
        free(list);
        return -ENOMEM;
    }

    int rc = 0;
    uint32_t b = e->starting_block;      /* the block we're looking at */

    for (uint32_t i = 0; i < count; i++) {
        /* Check b BEFORE using it as an index into fs->fat or seen. */
        if (b < 1 || b >= N) {           /* block 0 or past the end */
            rc = -EUCLEAN;
            break;
        }
        if (fs->fat[b] == QFST_FAT_FREE) {   /* a file can't use a free block */
            rc = -EUCLEAN;
            break;
        }
        if (seen[b]) {                   /* we've been here: a loop */
            rc = -EUCLEAN;
            break;
        }

        /* This block is good: remember it and add it to the list. */
        seen[b] = 1;
        list[i] = (uint16_t)b;

        /* The FAT entry of this block tells us the next block. */
        uint16_t next = fs->fat[b];
        int is_last = (i == count - 1);

        if (is_last && next != QFST_FAT_END) {
            rc = -EUCLEAN;               /* chain is longer than the size */
            break;
        }
        if (!is_last && next == QFST_FAT_END) {
            rc = -EUCLEAN;               /* chain ends before the size */
            break;
        }
        b = next;
    }

    free(seen);
    if (rc < 0) {
        free(list);
        return rc;
    }
    *blocks = list;
    *n = count;
    return 0;
}

/*
** TODO: qfst_read_data (used by read_file, and by a FUSE read).
** Copy up to `size` bytes of the file, starting `offset` bytes in, into
** buf; return how many were copied (0 at or past the end of the file).
** Byte pos of the file is byte pos % B of block chain[pos / B]. Never
** copy past file_size.
*/
long qfst_read_data(qfst *fs, const qfst_direntry *e, uint32_t offset,
                    uint32_t size, uint8_t *buf)
{
    /* Nothing to read at or past the end of the file. */
    if (offset >= e->file_size || size == 0)
        return 0;
    /* Never copy past file_size. */
    if (size > e->file_size - offset)
        size = e->file_size - offset;

    /* Get the whole chain first; this also checks it for damage. */
    uint16_t *chain;
    uint32_t n;
    int rc = qfst_chain(fs, e, &chain, &n);
    if (rc < 0)
        return rc;

    uint32_t B = fs->sb.bytes_per_block;
    uint8_t *block = malloc(B);
    if (block == NULL) {
        free(chain);
        return -ENOMEM;
    }

    /*
    ** Byte `pos` of the file is byte pos % B of block chain[pos / B].
    ** Each pass copies from one block: from `within` to the end of the
    ** block, or less if fewer bytes are still wanted.
    */
    uint32_t done = 0;                   /* bytes copied into buf so far */
    while (done < size) {
        uint32_t pos    = offset + done; /* position in the file */
        uint32_t within = pos % B;       /* position inside its block */
        uint32_t take   = B - within;    /* bytes left in this block */
        if (take > size - done)
            take = size - done;          /* don't take more than wanted */

        /* qfst_read_block reads from the START of the block, so read up
        ** to the last byte we need and copy from `within`. */
        rc = qfst_read_block(fs, chain[pos / B], block, within + take);
        if (rc < 0)
            break;
        memcpy(buf + done, block + within, take);
        done += take;
    }

    free(block);
    free(chain);
    if (rc < 0)
        return rc;                 /* a block couldn't be read */
    return (long)done;             /* number of bytes copied */
}

/*
** TODO: qfst_add (spec "Operations: Add a file"; used by write_file).
** 1. Check everything first, changing nothing: the name is valid
**    (-EINVAL), not already in use (-EEXIST); there is a never-used
**    entry, or else a deleted one (-ENOSPC); and there are n free
**    blocks, lowest-numbered first, starting at block 1 (-ENOSPC).
** 2. Write in this order, so a crash can only leave lost blocks:
**    the data into the blocks (only the file's bytes in the last one),
**    then the chain in fs->fat with 0xFFFF at the end, update
**    available_blocks, set fs->dirty and qfst_sync(fs);
**    then the directory entry (permissions as given, owner and group 0,
**    starting block 0xFFFF for an empty file), then available_direntries.
** 3. Return the entry's index.
*/
int qfst_add(qfst *fs, const char *name, const uint8_t *data,
             uint32_t size, uint8_t permissions)
{
    /* ---- Step 1: every check before the first write ---- */
    if (!qfst_name_valid(name))
        return -EINVAL;

    qfst_direntry e;
    int rc = qfst_find(fs, name, &e);
    if (rc >= 0)
        return -EEXIST;
    if (rc != -ENOENT)
        return rc;                            /* a read error */

    /*
    ** Entry: the first never-used one in table order; only if there is
    ** none, the first deleted one. Keeping deleted entries as long as
    ** possible keeps the chance to undelete them.
    */
    int slot = -1, first_deleted = -1;
    for (int i = 0; i < QFST_NUM_ENTRIES; i++) {
        rc = qfst_read_entry(fs, i, &e);
        if (rc < 0)
            return rc;
        unsigned char first = (unsigned char)e.filename[0];
        if (first == QFST_ENTRY_UNUSED) {
            slot = i;
            break;
        }
        if (first == QFST_ENTRY_DELETED && first_deleted < 0)
            first_deleted = i;
    }
    if (slot < 0)
        slot = first_deleted;
    if (slot < 0)
        return -ENOSPC;                       /* no free entry */

    /* Blocks: the n free ones with the lowest numbers, from block 1. */
    uint32_t n = qfst_blocks_needed(fs, size);
    uint32_t N = fs->sb.total_blocks;
    uint32_t slots = n;            /* malloc at least 1 so free() is safe */
    if (slots == 0)
        slots = 1;
    uint16_t *blocks = malloc(slots * sizeof(uint16_t));
    if (blocks == NULL)
        return -ENOMEM;
    uint32_t found = 0;
    for (uint32_t b = 1; b < N && found < n; b++) {
        if (fs->fat[b] == QFST_FAT_FREE) {
            blocks[found] = (uint16_t)b;
            found++;
        }
    }
    if (found < n) {
        free(blocks);
        return -ENOSPC;                       /* not enough free blocks */
    }

    /* ---- Step 2: write data, then FAT, then the entry ---- */
    /*
    ** Data first. Every block but the last is full; the last gets only
    ** the file's remaining bytes, so the rest of it is left as it was.
    */
    uint32_t B = fs->sb.bytes_per_block;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t *piece = data + (size_t)i * B;  /* this block's bytes */
        uint32_t len = B;                             /* a full block...    */
        if (i == n - 1)
            len = size - i * B;              /* ...except the last one */

        rc = qfst_write_block(fs, blocks[i], piece, len);
        if (rc < 0) {
            free(blocks);
            return rc;
        }
    }

    /* FAT: each block points to the next; the last one ends the chain.
    ** Then write the FAT and superblock now with qfst_sync, before the
    ** entry exists, so a crash here can only leave lost blocks. */
    for (uint32_t i = 0; i < n; i++) {
        if (i == n - 1)
            fs->fat[blocks[i]] = QFST_FAT_END;   /* last block */
        else
            fs->fat[blocks[i]] = blocks[i + 1];  /* points to the next */
    }
    fs->sb.available_blocks -= (uint16_t)n;
    fs->dirty = 1;
    rc = qfst_sync(fs);
    if (rc < 0) {
        free(blocks);
        return rc;
    }

    /* Entry: zero all 32 bytes first so a reused deleted entry keeps
    ** none of its old name, then fill in the fields. */
    memset(&e, 0, sizeof(e));
    memcpy(e.filename, name, strlen(name));   /* <= 22, so a NUL follows */
    e.permissions    = permissions;
    e.owner_id       = 0;
    e.group_id       = 0;
    if (n > 0)
        e.starting_block = blocks[0];
    else
        e.starting_block = QFST_NO_BLOCK;     /* empty file: no blocks */
    e.file_size      = size;
    free(blocks);
    rc = qfst_write_entry(fs, slot, &e);
    if (rc < 0)
        return rc;

    /* Last: one fewer free entry (written back by qfst_close/qfst_sync). */
    fs->sb.available_direntries -= 1;
    fs->dirty = 1;
    return slot;
}

/*
** TODO: qfst_delete (spec "Operations: Delete a file"; used by
** delete_file).
** Find the in-use file (-ENOENT if none) and get its chain (return the
** error if it's damaged, changing nothing). Write 0xE5 over the FIRST
** BYTE ONLY of its entry and write the entry FIRST; then set each block's
** FAT entry to 0x0000, add n to available_blocks and 1 to
** available_direntries, and set fs->dirty. Data blocks are not touched.
*/
int qfst_delete(qfst *fs, const char *name)
{
    qfst_direntry e;
    int idx = qfst_find(fs, name, &e);
    if (idx < 0)
        return idx;                           /* -ENOENT or a read error */

    /* Get the chain before changing anything: if it's damaged we don't
    ** know which blocks are this file's, so delete nothing. */
    uint16_t *chain;
    uint32_t n;
    int rc = qfst_chain(fs, &e, &chain, &n);
    if (rc < 0)
        return rc;

    /*
    ** Directory entry FIRST. Only the first byte changes to 0xE5; the
    ** other 31 bytes are written back exactly as they were read, which
    ** keeps the rest of the name, the start, and the size for undelete.
    */
    e.filename[0] = (char)QFST_ENTRY_DELETED;
    rc = qfst_write_entry(fs, idx, &e);
    if (rc < 0) {
        free(chain);
        return rc;
    }

    /* Then free the chain in the FAT and update both counts. These reach
    ** the image at qfst_close (or qfst_sync). Data blocks aren't touched. */
    for (uint32_t i = 0; i < n; i++)
        fs->fat[chain[i]] = QFST_FAT_FREE;
    fs->sb.available_blocks += (uint16_t)n;
    fs->sb.available_direntries += 1;
    fs->dirty = 1;

    free(chain);
    return 0;
}

/*
** TODO: qfst_undelete (spec "Undelete"; used by undelete_file).
** 1. -EINVAL if the name isn't valid; -EEXIST if it's in use.
** 2. In table order, look at deleted entries (first byte 0xE5) whose
**    name is the same length as `name` and matches it after the first
**    character.
** 3. One can be undeleted if its file is empty, or if blocks s .. s+n-1
**    (s = starting block, n = ceil(size / B)) are all >= 1, below
**    total_blocks, and free in the FAT.
** 4. For the first that can: link s -> s+1 -> ... -> 0xFFFF in the FAT,
**    update available_blocks, set fs->dirty and qfst_sync(fs); then
**    restore the first character and write the entry; then update
**    available_direntries. Return the entry's index.
** 5. Otherwise return -EBUSY if some entry matched, else -ENOENT.
*/
int qfst_undelete(qfst *fs, const char *name)
{
    /* Step 1: the name must be valid and not already in use. */
    if (!qfst_name_valid(name))
        return -EINVAL;
    qfst_direntry e;
    int rc = qfst_find(fs, name, &e);
    if (rc >= 0)
        return -EEXIST;
    if (rc != -ENOENT)
        return rc;                            /* a read error */

    size_t len = strlen(name);
    uint32_t N = fs->sb.total_blocks;
    int matched = 0;      /* did any deleted entry match the name? */

    for (int i = 0; i < QFST_NUM_ENTRIES; i++) {
        rc = qfst_read_entry(fs, i, &e);
        if (rc < 0)
            return rc;

        /*
        ** Step 2: a deleted entry whose name has the same length and
        ** matches after the first character (that byte is now 0xE5, so
        ** it can't be compared). strnlen can't run past a 23-byte name
        ** with no NUL; such a name is 23 long and never matches.
        */
        if ((unsigned char)e.filename[0] != QFST_ENTRY_DELETED)
            continue;
        if (strnlen(e.filename, sizeof(e.filename)) != len ||
            memcmp(e.filename + 1, name + 1, len - 1) != 0)
            continue;
        matched = 1;

        /*
        ** Step 3: can it be undeleted? An empty file always can. Otherwise
        ** we assume the file was contiguous: blocks s .. s+n-1 must be
        ** real blocks (1 <= s, s+n <= N) and all free in the FAT.
        */
        uint32_t n = qfst_blocks_needed(fs, e.file_size);
        uint32_t s = e.starting_block;
        if (n > 0) {
            if (s < 1 || s + n > N)
                continue;
            int all_free = 1;
            for (uint32_t b = s; b < s + n; b++) {
                if (fs->fat[b] != QFST_FAT_FREE) {
                    all_free = 0;
                    break;
                }
            }
            if (!all_free)
                continue;                     /* reused: try the next one */

            /* Step 4: FAT first (s -> s+1 -> ... -> 0xFFFF) and sync, so a
            ** crash before the entry is written only leaves lost blocks. */
            uint32_t last = s + n - 1;
            for (uint32_t b = s; b < last; b++)
                fs->fat[b] = (uint16_t)(b + 1);   /* points to the next */
            fs->fat[last] = QFST_FAT_END;         /* last block */
            fs->sb.available_blocks -= (uint16_t)n;
            fs->dirty = 1;
            rc = qfst_sync(fs);
            if (rc < 0)
                return rc;
        }

        /* Then put back the first character the user gave and write the
        ** entry; the other 31 bytes were never changed by delete. */
        e.filename[0] = name[0];
        rc = qfst_write_entry(fs, i, &e);
        if (rc < 0)
            return rc;
        fs->sb.available_direntries -= 1;
        fs->dirty = 1;
        return i;
    }

    /* Step 5: nothing was changed. Say why. */
    if (matched)
        return -EBUSY;     /* a name matched, but its blocks were reused */
    return -ENOENT;        /* no deleted entry had that name */
}
