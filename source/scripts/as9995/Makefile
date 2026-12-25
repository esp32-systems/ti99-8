# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Builds as9995, the TMS9900 / TMS9995 assembler, into build/ at the top
#       Date :      18th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

BUILD   = ../../../build
CC      = cc
CFLAGS  = -O2 -Wall -Wextra -std=c99 -D_POSIX_C_SOURCE=200809L

.PHONY: all clean

all: $(BUILD)/as9995

$(BUILD)/as9995: as9995.c
	mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(BUILD)/as9995
