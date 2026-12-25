// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_hexbus.c
//      Purpose :   OSO, the Hexbus interface, and the bus : messages to the devices on it
//                  (ti8_drive.c), and their replies.
//      Date :      18th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The registers (ROM1's Hexbus DSR, documents/reference/rom-source/rom1/hexbus.asm) : read $5FF8 the data
//      read, $5FFA the status, $5FFC the control, $5FFE the transmit ; write $5FF8 the
//      transmit, $5FFA the control. Status bits (TI's bit 0 is $80) : HSKWT $80 a byte
//      written and taken, HSKRD $40 a byte read, BAVIAS $20, BAVAIS $10 (these four
//      cleared by reading the status), SBAV $08, WBUSY $04, RBUSY $02, SHSK $01. Control :
//      WIEN $80, RIEN $40, BAVIAEN $20, BAVAIEN $10, BAVC $08 (BAV low), WEN $04, REN $02.
//
//      Emulated a byte at a time, not a nibble : a byte written is taken at once (HSKWT),
//      and a device's reply is there a byte at a time while REN is on (HSKRD), the next
//      when the data register has been read. HSK is never held low.
//
//      A message (the DSR's Mxmit) starts when BAV goes low : the device code, the command,
//      the LUN, the record number, the buffer length and the data length (each two bytes,
//      low first), then the data. When it is all there, the device with that code (if
//      there is one) does it, and its reply is the data length (two bytes, low first), the
//      data and a status byte. With no such device nothing answers : the DSR times out.
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include <stdlib.h>
#include "ti8_local.h"

#define HSKWT       (0x80)
#define HSKRD       (0x40)
#define BAVIAS      (0x20)
#define BAVAIS      (0x10)
#define SBAV        (0x08)

#define BAVC        (0x08)
#define WEN         (0x04)
#define REN         (0x02)

#define HEADER      (9)                                                             // A message's fixed part.
#define MESSAGE_MAX (HEADER + 0x10000)
#define REPLY_MAX   (3 + 0x10000)

static uint8_t status,control,transmit,data;
static uint8_t *message;                                                            // The message coming in,
static int32_t messageLength;
static bool messageDone;                                                            // complete (and answered).
static uint8_t *reply;                                                              // The reply going out,
static int32_t replyLength,replyNext;                                               // and the next byte of it.

/**
 * @brief      The next byte of the reply into the data register, if there is one and
 *             reading is on.
 */
static void _NextByte(void) {
    if ((control & REN) == 0 || replyNext >= replyLength || (status & HSKRD)) return;
    data = reply[replyNext++];
    status |= HSKRD;
}

/**
 * @brief      A byte of the message : when it is all there, the device answers.
 */
static void _MessageByte(uint8_t byte) {
    if (message == NULL || reply == NULL) return;
    if (messageDone || messageLength >= MESSAGE_MAX) return;
    message[messageLength++] = byte;
    if (messageLength < HEADER) return;
    int32_t dataLength = message[7] | (message[8] << 8);
    if (messageLength < HEADER + dataLength) return;
    messageDone = true;
    HEXMESSAGE m = {
        .device = message[0],.command = message[1],.lun = message[2],
        .record = (uint16_t)(message[3] | (message[4] << 8)),
        .bufferLength = (uint16_t)(message[5] | (message[6] << 8)),
        .dataLength = (uint16_t)dataLength,.data = message + HEADER
    };
    uint16_t length = 0;
    int answer = DRVMessage(&m,reply + 2,&length);                                  // The drives : -1 not theirs.
    if (answer < 0) return;                                                         // Nobody : no reply.
    reply[0] = length & 0xFF;reply[1] = length >> 8;
    reply[2 + length] = (uint8_t)answer;
    replyLength = 3 + length;replyNext = 0;
    _NextByte();
}

static uint8_t _Read(uint16_t reg) {
    switch (reg) {
        case 4: {                                                                   // Data : the next byte follows.
            uint8_t d = data;
            status &= ~HSKRD;
            _NextByte();
            return d;
        }
        case 5: {                                                                   // Status : HSKWT, BAVIAS, BAVAIS
            uint8_t s = status;                                                     // cleared (HSKRD stays until the
            status &= ~(HSKWT | BAVIAS | BAVAIS);                                   // byte is read : the DSR polls it).
            return s;
        }
        case 6: return control;
        case 7: return transmit;
    }
    return 0;
}

static void _Write(uint16_t reg,uint8_t value) {
    switch (reg) {
        case 4:                                                                     // Transmit : sent, and taken.
            transmit = value;
            if (control & WEN) { _MessageByte(value);status |= HSKWT; }
            break;
        case 5: {                                                                   // Control.
            bool wasLow = (control & BAVC) != 0,low = (value & BAVC) != 0;
            control = value;
            if (low && !wasLow) {                                                   // BAV down : a message starts.
                messageLength = 0;messageDone = false;replyLength = replyNext = 0;
                status |= SBAV | BAVIAS;
            }
            if (!low && wasLow) {                                                   // BAV up : it is over.
                replyLength = replyNext = 0;
                status = (status & ~SBAV) | BAVAIS;
            }
            if ((value & REN) == 0) status &= ~HSKRD;
            _NextByte();
            break;
        }
    }
}

void HEXInitialise(void) {
    message = malloc(MESSAGE_MAX);reply = malloc(REPLY_MAX);                        // (In PSRAM on the board.)
    MEMSetDevice(MEMD_OSO,_Read,_Write);
    DRVInitialise();
}

void HEXReset(void) {
    status = control = transmit = data = 0;
    messageLength = 0;messageDone = false;replyLength = replyNext = 0;
    DRVReset();
}
