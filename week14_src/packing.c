/*
** packing.c -- Why the on-disk structures must be packed
** Week 14, slide "Packed Structures and Byte Order"
**
** The same superblock fields declared twice: once normally, once inside
** #pragma pack(push, 1). offsetof() shows where the compiler put each
** field. The QFS-T spec says total_blocks is at offset 1 -- only the
** packed version agrees.
*/
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

struct unpacked_sb {
    uint8_t  fs_type;
    uint16_t total_blocks;
    uint16_t available_blocks;
    uint16_t bytes_per_block;
    uint8_t  total_direntries;
    uint8_t  available_direntries;
    uint8_t  version;
    uint16_t fat_blocks;
    uint8_t  reserved[5];
    char     label[15];
};

#pragma pack(push, 1)
struct packed_sb {
    uint8_t  fs_type;
    uint16_t total_blocks;
    uint16_t available_blocks;
    uint16_t bytes_per_block;
    uint8_t  total_direntries;
    uint8_t  available_direntries;
    uint8_t  version;
    uint16_t fat_blocks;
    uint8_t  reserved[5];
    char     label[15];
};
#pragma pack(pop)

#define SHOW(field) \
    printf("%-22s %8zu %8zu\n", #field, \
           offsetof(struct unpacked_sb, field), \
           offsetof(struct packed_sb, field))

int main(void)
{
    printf("%-22s %8s %8s\n", "field", "unpacked", "packed");
    SHOW(fs_type);
    SHOW(total_blocks);
    SHOW(available_blocks);
    SHOW(bytes_per_block);
    SHOW(version);
    SHOW(fat_blocks);
    SHOW(label);
    printf("%-22s %8zu %8zu\n", "sizeof", sizeof(struct unpacked_sb),
           sizeof(struct packed_sb));
    return 0;
}
