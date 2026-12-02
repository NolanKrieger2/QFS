/*
** fat16_list.c -- list_information for a FAT16 image
** Week 14 demo "list_information for FAT16"
**
** Usage:  ./fat16_list fat16.img          (packed structs: right)
**         ./fat16_list -u fat16.img       (unpacked structs: wrong)
**         ./fat16_list -c NOTES.TXT fat16.img   (also follow a chain)
**
** A trimmed version of last year's FAT16_info.c, printing in the style of
** QFS's list_information: the boot sector's numbers, where each region
** starts, and the root directory as Name / Size / Start. FAT16 is the
** model for QFS-T: a boot sector, a table of 16-bit next-cluster entries,
** and a directory of 32-byte entries -- all little-endian and packed.
**
** With -u, the same fields are read through a struct declared WITHOUT
** #pragma pack, to show what the compiler's padding does to the offsets.
*/
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/*
** The FAT16 boot sector, from byte 0. Declared twice with the same
** fields: once normally and once packed.
*/
#define BOOT_SECTOR_FIELDS                                           \
    uint8_t  jump[3];                                                \
    char     oem[8];                                                 \
    uint16_t bytes_per_sector;      /* offset 11 (0x0B) on disk */   \
    uint8_t  sectors_per_cluster;   /* offset 13 */                  \
    uint16_t reserved_sectors;      /* offset 14: sectors before FAT */ \
    uint8_t  num_fats;              /* offset 16: usually 2 copies */ \
    uint16_t root_entry_count;      /* offset 17 */                  \
    uint16_t total_sectors_short;   /* offset 19 */                  \
    uint8_t  media_descriptor;                                       \
    uint16_t sectors_per_fat;       /* offset 22 */                  \
    uint16_t sectors_per_track;                                      \
    uint16_t num_heads;                                              \
    uint32_t hidden_sectors;                                         \
    uint32_t total_sectors_long;    /* used if the short one is 0 */  \
    uint8_t  drive_number;                                           \
    uint8_t  reserved1;                                              \
    uint8_t  boot_signature;                                         \
    uint32_t volume_id;                                              \
    char     volume_label[11];      /* offset 43 (0x2B) */           \
    char     fs_type[8];            /* offset 54 (0x36): "FAT16   " */

struct boot_unpacked { BOOT_SECTOR_FIELDS };

#pragma pack(push, 1)
struct boot_packed { BOOT_SECTOR_FIELDS };

/* A FAT16 directory entry: 32 bytes, like a QFS directory entry. */
struct dir_entry {
    char     name[11];          /* "HELLO   TXT": 8 + 3, space-padded  */
    uint8_t  attr;              /* 0x08 volume label, 0x0F long name   */
    uint8_t  reserved[14];      /* times and dates (not used here)     */
    uint16_t first_cluster;     /* offset 26: like QFS starting_block  */
    uint32_t file_size;         /* offset 28: like QFS file_size       */
};
#pragma pack(pop)

_Static_assert(sizeof(struct boot_packed) == 62, "packed boot sector");
_Static_assert(sizeof(struct dir_entry) == 32, "directory entry");

/* "HELLO   TXT" -> "HELLO.TXT" */
static void short_name(const char raw[11], char out[13])
{
    int n = 0;
    for (int i = 0; i < 8 && raw[i] != ' '; i++)
        out[n++] = raw[i];
    if (raw[8] != ' ') {
        out[n++] = '.';
        for (int i = 8; i < 11 && raw[i] != ' '; i++)
            out[n++] = raw[i];
    }
    out[n] = '\0';
}

int main(int argc, char *argv[])
{
    int unpacked = 0;
    const char *chain_of = NULL;
    int argi = 1;
    while (argi < argc - 1) {
        if (strcmp(argv[argi], "-u") == 0)
            unpacked = 1, argi++;
        else if (strcmp(argv[argi], "-c") == 0 && argi + 2 < argc)
            chain_of = argv[argi + 1], argi += 2;
        else
            break;
    }
    if (argi != argc - 1) {
        fprintf(stderr, "Usage: %s [-u] [-c NAME] <fat16 image>\n", argv[0]);
        return 1;
    }
    FILE *fp = fopen(argv[argi], "rb");
    if (fp == NULL) {
        perror(argv[argi]);
        return 1;
    }

    /* Read the boot sector through the packed (or unpacked) struct. */
    struct boot_packed bs;
    if (unpacked) {
        struct boot_unpacked u;
        if (fread(&u, sizeof u, 1, fp) != 1)
            return 1;
        printf("(unpacked struct: %zu bytes; bytes_per_sector at offset "
               "%zu instead of 11)\n", sizeof u,
               offsetof(struct boot_unpacked, bytes_per_sector));
        bs.bytes_per_sector    = u.bytes_per_sector;
        bs.sectors_per_cluster = u.sectors_per_cluster;
        bs.reserved_sectors    = u.reserved_sectors;
        bs.num_fats            = u.num_fats;
        bs.root_entry_count    = u.root_entry_count;
        bs.sectors_per_fat     = u.sectors_per_fat;
        memcpy(bs.volume_label, u.volume_label, 11);
    } else if (fread(&bs, sizeof bs, 1, fp) != 1) {
        return 1;
    }

    printf("%-24s%.11s\n", "Label:", bs.volume_label);
    printf("%-24s%u bytes\n", "Sector size:", bs.bytes_per_sector);
    printf("%-24s%u\n", "Sectors per cluster:", bs.sectors_per_cluster);
    printf("%-24s%u\n", "Reserved sectors:", bs.reserved_sectors);
    printf("%-24s%u x %u sectors\n", "FATs:", bs.num_fats,
           bs.sectors_per_fat);
    printf("%-24s%u\n", "Root entries:", bs.root_entry_count);
    if (unpacked) {
        fclose(fp);
        return 0;                   /* the rest would be garbage too */
    }

    /* Where the regions start, in bytes. */
    long S = bs.bytes_per_sector;
    long fat_off  = bs.reserved_sectors * S;
    long root_off = fat_off + (long)bs.num_fats * bs.sectors_per_fat * S;
    long data_off = root_off + (long)bs.root_entry_count * 32;
    printf("%-24s%ld\n%-24s%ld\n%-24s%ld\n", "FAT at:", fat_off,
           "Root directory at:", root_off, "Data (cluster 2) at:",
           data_off);

    /* The root directory, as Name / Size / Start. */
    printf("\n%-22s %10s %6s\n", "Name", "Size", "Start");
    uint16_t chain_start = 0;
    fseek(fp, root_off, SEEK_SET);
    for (int i = 0; i < bs.root_entry_count; i++) {
        struct dir_entry e;
        if (fread(&e, sizeof e, 1, fp) != 1)
            break;
        unsigned char first = (unsigned char)e.name[0];
        if (first == 0x00)
            break;                  /* FAT16: 0x00 = no more entries */
        char name[13];
        short_name(e.name, name);
        if (e.attr == 0x0F)         /* piece of a long file name */
            continue;
        if (e.attr & 0x08)          /* the volume label entry */
            continue;
        if (first == 0xE5) {        /* deleted: same mark as QFS-T */
            name[0] = '?';
            printf("%-22s %10u %6u   (deleted)\n", name, e.file_size,
                   e.first_cluster);
            continue;
        }
        printf("%-22s %10u %6u\n", name, e.file_size, e.first_cluster);
        if (chain_of && strcmp(name, chain_of) == 0)
            chain_start = e.first_cluster;
    }

    /* Follow one file's chain through the first FAT. */
    if (chain_start != 0) {
        printf("\n%s: clusters", chain_of);
        uint16_t c = chain_start;
        for (int steps = 0; steps < 65536 && c >= 2 && c < 0xFFF8; steps++) {
            printf(" %u", c);
            fseek(fp, fat_off + 2L * c, SEEK_SET);   /* entry c */
            if (fread(&c, 2, 1, fp) != 1)
                break;
        }
        printf(" -> end (0x%04X)\n", c);
    }
    fclose(fp);
    return 0;
}
