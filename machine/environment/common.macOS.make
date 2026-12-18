# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      common.macosx.make
#       Purpose :   Common make
#       Date :      4th December 2026
#		Author :    Paul Robson (paul@robsons.org.uk)
#       Modified by : Giovanni Pozzobon (giovanni.pozzobon@gmail.com)
#
# *******************************************************************************************
# *******************************************************************************************

OS = macOS

# *******************************************************************************************
#
#                                       Configuration
#
# *******************************************************************************************

CC = gcc
PYTHON = python3
PIO = pio
#
#       The board's USB-C port (USB Serial/JTAG) : upload and the log.
#
SERIAL_PORT = /dev/cu.usbmodem1101
SERIAL_BAUD_RATE = 115200

# *******************************************************************************************
#
#                                       Directories
#
# *******************************************************************************************

#
#       Where the build environment files are (e.g. like this)
#
BUILDENVDIR = $(ROOTDIR)environment/
#
#       Source related files.
#
SOURCEDIR = $(ROOTDIR)source/

# *******************************************************************************************
#
#                   Uncommenting .SILENT will shut the whole build up.
#
# *******************************************************************************************

ifndef VERBOSE
.SILENT:
endif


