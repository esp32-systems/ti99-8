# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   The TI-99/8 emulator : the board (make compile / upload) or the PC
#                   (make emulator / run)
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

include ../environment/system.make

APPNAME = ti99_8
CPU_DEBUGGER = 1
#
#       make run : the cartridges in disks/ are the storage.
#
RUNARGS = -storage $(abspath $(ROOTDIR)../disks)

include $(BUILDENVDIR)board.make
