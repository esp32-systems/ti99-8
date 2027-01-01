# *******************************************************************************************
#
#       The memory (memory.c : the decoders and the mapper), checked on the host.
#
#       make        : runs the checks, printing each failure and a total.
#
# *******************************************************************************************

LIB = ../../components
APP = ../../components/ti99_8
BUILD = build

all: $(BUILD)/memtest
	$(BUILD)/memtest

INCLUDES = $(foreach part,common roms storage tms9995 sn76496 tms5220 ti99_8 usb,-I$(LIB)/$(part)/include -I$(LIB)/../shared/systems/$(part)/include -I$(LIB)/../shared/parts/$(part)/include)

$(BUILD)/memtest: memtest.c $(APP)/src/ti8_memory.c $(APP)/src/ti8_local.h $(LIB)/../shared/parts/tms9995/src/tms9995.c
	mkdir -p $(BUILD)
	gcc -O2 -Wall -Werror -DRUNTIME -I$(APP)/src $(INCLUDES) memtest.c $(APP)/src/ti8_memory.c $(LIB)/../shared/parts/tms9995/src/tms9995.c -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
