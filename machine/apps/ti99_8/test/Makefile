# *******************************************************************************************
#
#       The memory (memory.c : the decoders and the mapper), checked on the host.
#
#       make        : runs the checks, printing each failure and a total.
#
# *******************************************************************************************

LIB = ../../../library
APP = ..
BUILD = build

all: $(BUILD)/memtest
	$(BUILD)/memtest

$(BUILD)/memtest: memtest.c ti99_8.h $(APP)/memory.c $(APP)/machine.h $(APP)/roms.c $(LIB)/tms9995/src/tms9995.c
	mkdir -p $(BUILD)
	gcc -O2 -Wall -Werror -DRUNTIME -I. -I$(APP) -I$(LIB)/common/include -I$(LIB)/tms9995/include -I$(LIB)/output/include \
		memtest.c $(APP)/memory.c $(APP)/roms.c $(LIB)/tms9995/src/tms9995.c -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
