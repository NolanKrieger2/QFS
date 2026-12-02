#!/bin/bash
# undelete_wrong.sh -- toyfat's "When Undelete Is Wrong" on a real image
# Week 14 demo "When Undelete Is Wrong"
#
# Usage:  ./undelete_wrong.sh [<dir with your programs>]     (default: .)
#
# One-block files alpha, bravo, charlie take blocks 1, 2, 3. Deleting
# bravo frees block 2, so the two-block file xray lands in blocks 2 and 4.
# Delete xray, then charlie: blocks 2 and 3 are free, so undelete guesses
# xray was there -- and succeeds, with charlie's old data as its second
# block. (The names have different lengths on purpose: undelete can't see
# a deleted name's first letter, so "?ravo" would also match "bravo".)

P=${1:-.}
case "$P" in /*) ;; *) P="$PWD/$P" ;; esac
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
cd "$WORK" || exit 1

dd if=/dev/zero of=u.img bs=1M count=1 status=none
"$P/mkfs_qfs" u.img
fill() { head -c "$2" /dev/zero | tr '\0' "$3" > "$1"; }
fill alpha 512 A; fill bravo 512 B; fill charlie 512 C; fill xray 1024 X
for f in alpha bravo charlie; do "$P/write_file" u.img "$f"; done
"$P/delete_file" u.img bravo
"$P/write_file" u.img xray                 # lands in blocks 2 and 4
echo "FAT entries 0-4 (xray is 2 -> 4):"; xxd -s 8192 -l 10 u.img
"$P/delete_file" u.img xray
"$P/delete_file" u.img charlie
"$P/undelete_file" u.img xray && echo "undelete_file xray: succeeded"
echo "FAT entries 0-4 now (2 -> 3):"; xxd -s 8192 -l 10 u.img
"$P/read_file" u.img xray xray.out
printf 'xray.out, first byte of each block: %s %s\n' \
    "$(head -c 1 xray.out)" "$(tail -c 512 xray.out | head -c 1)"
cmp -s xray xray.out && echo "xray.out matches xray" ||
    echo "xray.out does NOT match xray"
"$P/check_qfs" u.img
