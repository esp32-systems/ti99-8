// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti99_8.h
//      Purpose :   Single include file for the whole library
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "common_module.h"                                                          // Hardware & logging
#include "display_module.h"                                                         // HDMI display
#include "usb_module.h"                                                             // USB devices
#include "psram_module.h"                                                           // PSRAM
#include "keyboard_module.h"                                                        // Keyboard
#include "hid_module.h"                                                             // Mouse and gamepad
#include "storage_module.h"                                                         // Files : SD card or USB key
#include "output_module.h"                                                          // The picture and sound sources
#include "sound_module.h"                                                           // Sound output
#include "tms9995_module.h"                                                         // TMS9995 CPU
#include "vdp_module.h"                                                             // V9938 (TMS9918 modes) video
#include "sn76496_module.h"                                                         // SN76496 sound
#include "tms5220_module.h"                                                         // TMS5200 / TMS5220 speech
