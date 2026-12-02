/*
** endian.c -- Reading a little-endian uint16_t two ways
** Week 14, slide "Packed Structures and Byte Order"
**
** QFS-T stores every multi-byte number low byte first. xxd shows the
** first FAT entries of sample.img as  feff 0200 0700 ...  -- here are
** those bytes, read by assembling them by hand and by memcpy into a
** uint16_t (which is what fread into a uint16_t array does).
*/
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    /* The first 8 bytes of the FAT in sample.img, as on disk. */
    const uint8_t bytes[8] = { 0xfe, 0xff, 0x02, 0x00, 0x07, 0x00,
                               0xff, 0xff };

    for (int i = 0; i < 4; i++) {
        const uint8_t *p = bytes + 2 * i;
        uint16_t by_hand = (uint16_t)(p[0] | (p[1] << 8));
        uint16_t by_copy;
        memcpy(&by_copy, p, 2);         /* the CPU is little-endian too */
        printf("FAT[%d]: bytes %02x %02x  by hand 0x%04X  memcpy 0x%04X"
               "  (%u)\n", i, p[0], p[1], by_hand, by_copy, by_hand);
    }
    return 0;
}
