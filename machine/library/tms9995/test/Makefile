# *******************************************************************************************
#
#       The TMS9995 emulation, checked on the host. Needs gcc, python3 and as9995 (tools/as9995, built to build/as9995).
#
#       make        : runs the checks (tests.py), printing each failure and a total.
#
# *******************************************************************************************

LIB = ../..
BUILD = build

all: $(BUILD)/harness
	python3 tests.py $(BUILD)

$(BUILD)/harness: harness.c $(LIB)/tms9995/src/tms9995.c $(LIB)/tms9995/include/cpu_execute.h $(LIB)/tms9995/include/tms9995_module.h
	mkdir -p $(BUILD)
	gcc -O2 -Wall -Werror -Wno-unused-result -DRUNTIME -I$(LIB)/common/include -I$(LIB)/tms9995/include harness.c $(LIB)/tms9995/src/tms9995.c -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
