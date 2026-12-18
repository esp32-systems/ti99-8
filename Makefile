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
#
# *******************************************************************************************

APPS := $(patsubst %/Makefile,%,$(wildcard machine/apps/*/Makefile))

.PHONY: build compile clean list emulators test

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
