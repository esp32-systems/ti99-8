# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Top level makefile : builds or cleans every application
#       Date :      9th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#		make / make build 	compile every app for the board
#		make clean 			remove every app's build directory
#		make list 			show the apps that will be processed
#		make emulators		build every app for the PC (SDL3), into build/<app> ; build/control
#		make test			build the emulator and run the checks (scripts/test.py)
#		make install		build the emulator and the tools, and copy them to $(PREFIX)/bin :
#							ti99_8, ti99_8-control (scripts/control.py), ti99_8-ucsddisk
#							(scripts/ucsddisk.py) and as9995. PREFIX is ~/.local unless given
#							(make install PREFIX=/usr/local). The ROMs are built in : nothing else.
#		make uninstall		remove them from $(PREFIX)/bin
#
# *******************************************************************************************

APPS := $(patsubst %/Makefile,%,$(wildcard machine/apps/*/Makefile))

.PHONY: build compile clean list emulators test install uninstall

PREFIX 		?= $(HOME)/.local
BINDIR 		= $(PREFIX)/bin

build compile clean:
	@for app in $(APPS); do \
		echo "==== $$app : $@ ====" ; \
		$(MAKE) -C $$app $(if $(filter build,$@),compile,$@) || exit 1; \
	done

emulators:
	@for app in $(APPS); do \
		echo "==== $$app : emulator ====" ; \
		$(MAKE) -C $$app emulator || exit 1; \
	done
	cp scripts/control.py build/control

list:
	@for app in $(APPS); do echo $$app; done

test: emulators
	$(MAKE) -s -C tools/as9995
	python3 scripts/test.py

install: emulators
	$(MAKE) -s -C tools/as9995
	install -d $(BINDIR)
	install -m 755 build/ti99_8 $(BINDIR)/ti99_8
	install -m 755 scripts/control.py $(BINDIR)/ti99_8-control
	install -m 755 scripts/ucsddisk.py $(BINDIR)/ti99_8-ucsddisk
	install -m 755 build/as9995 $(BINDIR)/as9995
	@echo "Installed in $(BINDIR)"

uninstall:
	rm -f $(BINDIR)/ti99_8 $(BINDIR)/ti99_8-control $(BINDIR)/ti99_8-ucsddisk $(BINDIR)/as9995
