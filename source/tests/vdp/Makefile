# *******************************************************************************************
#
#       The video chip's ports, and Graphics II's masks, checked on the host.
#
#       make        : runs the checks, printing each failure and a total.
#
# *******************************************************************************************

LIB = ../../components
BUILD = build

all: $(BUILD)/vdptest
	$(BUILD)/vdptest

$(BUILD)/vdptest: vdptest.c $(LIB)/vdp/src/*.c $(LIB)/vdp/include/*.h
	mkdir -p $(BUILD)
	gcc -O2 -Wall -Werror -DRUNTIME -I$(LIB)/../shared/systems/common/include -I$(LIB)/../shared/systems/display/include -I$(LIB)/vdp/include vdptest.c $(LIB)/vdp/src/*.c -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
