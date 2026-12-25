// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti99_8.h
//      Purpose :   Single include file for the whole library
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"                                                          // Hardware & logging
#include "display_module.h"                                                         // HDMI display
#include "usb_module.h"                                                             // USB devices
#include "keyboard_module.h"                                                        // Keyboard
#include "hid_module.h"                                                             // Mouse and gamepad
#include "storage_module.h"                                                         // Files : SD card or USB key
#include "tms9995_module.h"                                                         // TMS9995 CPU
#include "vdp_module.h"                                                             // V9938 (TMS9918 modes) video
#include "sn76496_module.h"                                                         // SN76496 sound
#include "tms5220_module.h"                                                         // TMS5200 / TMS5220 speech
#include "sound_module.h"                                                           // Sound output
#include "roms_module.h"                                                            // The ROMs, on the storage
#include "ti8_module.h"                                                             // The TI-99/8
#ifdef CPU_DEBUGGER
#include "cpu_debugger.h"
#endif
#include "control_module.h"                                                         // control.py, over the serial link
