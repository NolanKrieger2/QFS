# Week 14 -- Building and Testing QFS-T: lecture examples
CC     = gcc
CFLAGS = -Wall -O0 -pthread

PROGS = packing endian toyfat where fat16_list

all: $(PROGS)

%: %.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(PROGS) d_*.img

.PHONY: all clean
