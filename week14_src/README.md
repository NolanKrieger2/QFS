# CSC310 Week 14 — Building and Testing QFS-T: Lecture Examples

Build the C examples with `make`; remove build output with `make clean`.
The scripts take the folder holding **your** QFS-T programs as an argument
(default: the current folder), so they test your code, not ours.
`sample.img` is in `week13_src`.

| File | Slide | What it shows |
|---|---|---|
| `make_fat16.sh` | Mon demo: *list_information for FAT16* | Builds `fat16.img`, a 16 MiB FAT16 image, with `mkfs.fat` and the mtools commands `mcopy` and `mdel` — no mounting and no `sudo` (install mtools with `sudo apt install mtools` if needed). It holds `HELLO.TXT`, `NOTES.TXT` (3 clusters), a long-named file, and the deleted `OLD.TXT`. |
| `fat16.img` | Mon: *A FAT16 Boot Sector in xxd* and the demo results | The image the slides show, so the dumps match exactly (`make_fat16.sh` rebuilds it). |
| `fat16_list.c` | Mon: *fat16_list: The Same Job as list_information*, *The Same Bytes Without #pragma pack* | A trimmed version of last year's `FAT16_info.c` that prints the boot sector and root directory in `list_information`'s format. `-c NOTES.TXT` follows that file's chain through the FAT; `-u` reads the boot sector through an unpacked struct and prints the wrong values that result. |
| `packing.c` | Mon: *The Superblock: Two Reserved Bytes Become fat_blocks* | The superblock declared with and without `#pragma pack(push, 1)`, and `offsetof` for each field: unpacked, `total_blocks` is at offset 2 and the struct is 34 bytes; packed, offset 1 and 32 bytes. |
| `endian.c` | Mon: *A FAT16 Boot Sector in xxd* (the same idea for QFS-T's FAT) | The first FAT bytes of `sample.img` (`fe ff 02 00 07 00 ff ff`) read as `uint16_t` values two ways — by hand and with `memcpy` — giving `0xFFFE, 2, 7, 0xFFFF`. |
| `toyfat.c` | Wed: *Following a Chain*, *Allocating Lowest-First*, *Watching the FAT Change*, demo *When Undelete Is Wrong* | A 12-block FAT in memory, with one letter of "data" per block. Not QFS-T code (no image, no directory), but the same rules: lowest-first allocation, delete frees the chain, undelete assumes contiguous blocks. Its scenario ends with undelete succeeding with the wrong data. |
| `undelete_wrong.sh` | Wed demo: *When Undelete Is Wrong* | The same scenario on a real image, using your `mkfs_qfs`, `write_file`, `delete_file`, `undelete_file`, `read_file`, and `check_qfs`: `./undelete_wrong.sh ~/qfst`. |
| `roundtrip.sh` | Wed: *roundtrip.sh: Seven Sizes, Every Operation* | Writes, reads back, deletes, and undeletes files of 0, 1, 511, 512, 513, 1536, and 20000 bytes, comparing with `cmp` and running `check_qfs` after every step; then checks that error cases leave the image unchanged. |
| `where.c` | Wed: *Which Bytes Did delete_file Change?* | Names the superblock field, directory entry and field, FAT entry, or data block at a byte offset. `cmp -l before.img after.img \| ./where after.img -` explains every byte an operation changed. |
| `boundaries.sh` | Wed: *Four Ways to Find the Bugs* (boundary sizes) | Uses `truncate -s` to make images at each size where the rules change (9727 and 9728 bytes; 30 MiB and one byte more; 60 MiB and one more; 120 MiB and one more) and runs your `mkfs_qfs` and `list_information` on each. |
| `damage.sh` | Wed: *Testing check_qfs with damage.sh*, *One Bad FAT Entry, Three Problems* | `./damage.sh ../week13_src/sample.img ~/qfst` makes six damaged copies of `sample.img` with `printf` and `dd conv=notrunc`, and runs your `check_qfs` on each, printing the tags a correct checker reports next to yours. |
