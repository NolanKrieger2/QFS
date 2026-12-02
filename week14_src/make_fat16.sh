#!/bin/bash
# make_fat16.sh -- Build the small FAT16 image for Monday's demo
# Week 14 demo "list_information for FAT16"
#
# Usage:  ./make_fat16.sh            (makes fat16.img in this folder)
#
# No sudo and no mounting: mkfs.fat formats the file, and the mtools
# commands (mcopy, mdel) copy files in and delete them by reading and
# writing the image directly -- the same way your QFS-T programs work.
# If mcopy is missing:  sudo apt install mtools

set -e
rm -f fat16.img
truncate -s 16M fat16.img
mkfs.fat -F 16 -n "CSC310DEMO" -i 13101310 fat16.img > /dev/null

printf 'Hello from FAT16!\n' > HELLO.TXT
head -c 5000 /dev/zero | tr '\0' 'N' > NOTES.TXT       # several clusters
printf 'This file gets deleted.\n' > OLD.TXT
printf 'long names need extra directory entries\n' > "Long file name.txt"

export MTOOLS_SKIP_CHECK=1
mcopy -i fat16.img HELLO.TXT OLD.TXT NOTES.TXT ::/
mcopy -i fat16.img "Long file name.txt" ::/
mdel  -i fat16.img ::/OLD.TXT                            # leaves an 0xE5 entry
rm -f HELLO.TXT NOTES.TXT OLD.TXT "Long file name.txt"
echo "made fat16.img"
