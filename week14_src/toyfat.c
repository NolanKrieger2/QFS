/*
** toyfat.c -- A 12-block FAT in memory, to watch chains change
** Week 14, slides "Following a Chain", "Allocating Lowest-First",
** "Delete and Undelete in the FAT", and the "When Undelete Is Wrong" demo
**
** This is NOT QFS-T code: there is no image file, no directory, and each
** "block" holds a single letter so that we can see whose data is where.
** It uses the QFS-T rules, though: 0 = free, 0xFFFF = end of chain,
** entry 0 reserved, blocks allocated lowest-numbered first, delete
** clears the chain, and undelete assumes the blocks were contiguous.
**
** Usage:  ./toyfat          (runs the scenario from the slides)
*/
#include <stdint.h>
#include <stdio.h>

#define NBLOCKS  12
#define FREE     0x0000
#define END      0xFFFF
#define RESERVED 0xFFFE

static uint16_t fat[NBLOCKS];
static char     data[NBLOCKS];        /* one "byte" of data per block */

static void show(const char *what)
{
    printf("%-26s FAT:", what);
    for (int b = 0; b < NBLOCKS; b++) {
        if (fat[b] == RESERVED)   printf("  R");
        else if (fat[b] == END)   printf("  E");
        else if (fat[b] == FREE)  printf("  .");
        else                      printf(" %2u", fat[b]);
    }
    printf("   data: ");
    for (int b = 0; b < NBLOCKS; b++)
        putchar(data[b] ? data[b] : '-');
    putchar('\n');
}

/*
** Follow a chain of n blocks from `start`, checking every step. Prints
** the blocks and returns 0, or returns -1 at the first bad step.
*/
static int walk(const char *name, uint16_t start, int n)
{
    uint16_t b = start;
    printf("  %s:", name);
    for (int k = 0; k < n; k++) {
        if (b == 0 || b >= NBLOCKS || fat[b] == FREE) {
            printf("  bad block %u\n", b);
            return -1;
        }
        printf(" %u(%c)", b, data[b]);
        uint16_t next = fat[b];
        if ((k == n - 1) != (next == END)) {    /* END exactly at the end */
            printf("  wrong length\n");
            return -1;
        }
        b = next;
    }
    printf("\n");
    return 0;
}

/* Add a file of n blocks filled with `tag`. Returns its first block. */
static uint16_t add(char tag, int n)
{
    uint16_t got[NBLOCKS];
    int found = 0;
    for (int b = 1; b < NBLOCKS && found < n; b++)   /* lowest first */
        if (fat[b] == FREE)
            got[found++] = (uint16_t)b;
    if (found < n)
        return END;                                   /* no room */
    for (int k = 0; k < n; k++) {
        data[got[k]] = tag;
        fat[got[k]] = (k + 1 < n) ? got[k + 1] : END;
    }
    return got[0];
}

/* Delete: free every block in the chain. The data stays. */
static void del(uint16_t start, int n)
{
    uint16_t b = start;
    for (int k = 0; k < n; k++) {
        uint16_t next = fat[b];
        fat[b] = FREE;
        b = next;
    }
}

/* Undelete: assume blocks start .. start+n-1; all must be free. */
static int undel(uint16_t start, int n)
{
    if (start < 1 || start + n > NBLOCKS)
        return -1;
    for (int b = start; b < start + n; b++)
        if (fat[b] != FREE)
            return -1;
    for (int k = 0; k < n; k++)
        fat[start + k] = (k + 1 < n) ? (uint16_t)(start + k + 1) : END;
    return 0;
}

int main(void)
{
    fat[0] = RESERVED;
    show("format");

    uint16_t a = add('A', 1), b = add('B', 1), c = add('C', 1);
    show("add A(1) B(1) C(1)");
    del(b, 1);
    show("delete B");
    uint16_t x = add('X', 2);
    show("add X(2): fills the gap");
    walk("X", x, 2);

    del(x, 2);
    show("delete X");
    printf("  undelete X from block %u: %s\n", x,
           undel(x, 2) ? "refused, block 3 is C's" : "ok");

    del(c, 1);
    show("delete C");
    printf("  undelete X from block %u: %s\n", x,
           undel(x, 2) ? "refused" : "ok");
    show("after undelete X");
    walk("X", x, 2);
    (void)a;
    return 0;
}
