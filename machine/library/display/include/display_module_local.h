// *******************************************************************************************
// *******************************************************************************************
//
//      Name :       display_module_local.h
//      Purpose :    Display : library internals.
//      Date :       11th December 2026
//      Author :     Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

//
//      The HDMI mode : DSP_HDMI_VGA 1 is 640 x 480 60Hz (VGA timing, 25.175MHz), the video
//      shown 1:1 ; 0 is 1280 x 720 60Hz, the video shown 1.5 times the size in the middle.
//      The frame buffer is RGB888 (blue, green, red in memory), in PSRAM.
//
#ifndef DSP_HDMI_VGA
#define DSP_HDMI_VGA        (1)
#endif

#if DSP_HDMI_VGA
#define DSP_WIDTH           (640)                                                   // Pixels across
#define DSP_HEIGHT          (480)                                                   // Lines down
#else
#define DSP_WIDTH           (1280)
#define DSP_HEIGHT          (720)
#endif
#define DSP_BYTES_PER_PIXEL (3)
#define DSP_STRIDE          (DSP_WIDTH * DSP_BYTES_PER_PIXEL)                       // Bytes from one line to the next.

//
//      The ESP32-P4's MIPI DSI (2 lanes) drives the Lontium LT8912B, which turns it into
//      HDMI. The bridge is set up over the board's I2C bus. The DSI PHY is powered from the
//      chip's LDO channel 3, at 2.5V. These are the settings of Olimex's board demo.
//
#define DSI_LANES               (2)
#define DSI_LANE_MBPS           (1500)
#define DSI_PHY_LDO_CHANNEL     (3)
#define DSI_PHY_LDO_MV          (2500)
#define LT8912B_I2C_HZ          (400000)

//
//      720p : the video (640 x 480) is shown 1.5 times the size : 960 x 720, in the middle.
//      Every 2 pixels are 3 on the display ; even lines are 2 lines high, odd lines 1.
//
#if DSP_HDMI_VGA
#define OUT_WIDTH           (640)
#else
#define OUT_WIDTH           (960)
#endif
#define OUT_X               ((DSP_WIDTH - OUT_WIDTH) / 2)

//
//      The display task draws each video line at about the time a VGA monitor would show
//      it (31.78us lines of a 525 line, 60Hz frame). It runs on core 1, below the sound and
//      USB tasks.
//
#define DSP_FRAME_US        (16683)                                                 // A frame (59.94Hz)
#define DSP_LINE_NS         (31778)                                                 // A VGA line
#define DSP_TASK_CORE       (1)
#define DSP_TASK_PRIORITY   (3)

uint8_t *DSPGetFrameBuffer(void);                                                   // The frame buffer (display.c)
void DSPFlush(int y,int lines);                                                     // Make lines written show (cache).
void DSPStartHardware(void);                                                        // Start the HDMI output (display.c)
