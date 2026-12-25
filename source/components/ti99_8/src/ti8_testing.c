// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_testing.c
//      Purpose :   Tests, on the PC : traces, the sound as a file, and what a program does that is odd.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Each is a runtime option, with a value (help.txt) :
//
//          -trace <file>       Every instruction, with WP, ST and the cycles before it
//          -sound <file>       The sound as a WAV, in the machine's time whatever the speed. It isn't heard
//

#include "ti8_local.h"

#ifdef RUNTIME

#include <string.h>

#define SOUND_RATE      (44100)

bool ti8Testing = false;
static FILE *traceFile = NULL,*soundFile = NULL;
static uint32_t soundSamples = 0;

/**
 * @brief      A 16 bit mono WAV header, at the start of a file (again at the end, with the size).
 */
static void _WavHeader(FILE *f,uint32_t rate,uint32_t samples) {
    const uint32_t h[11] = { 0x46464952,36 + samples * 2,0x45564157,0x20746D66,16,
                             0x00010001,rate,rate * 2,0x00100002,0x61746164,samples * 2 };// RIFF WAVE fmt PCM mono, data
    fseek(f,0,SEEK_SET);
    for (int i = 0;i < 44;i++) fputc((h[i / 4] >> (i % 4 * 8)) & 0xFF,f);
    fseek(f,0,SEEK_END);
}

void TI8TestSample(int16_t sample) {
    fputc(sample & 0xFF,soundFile);fputc((sample >> 8) & 0xFF,soundFile);
    soundSamples++;
}

bool TI8TestIsRecording(void) { return soundFile != NULL; }

bool TI8TestOption(const char *option,const char *value) {
    if (strcmp(option,"-trace") == 0) ti8Testing = (traceFile = fopen(value,"w")) != NULL;
    else if (strcmp(option,"-sound") == 0) {
        soundFile = fopen(value,"wb");
        if (soundFile != NULL) _WavHeader(soundFile,SOUND_RATE,0);
    } else return false;
    return true;
}

void TI8TestInstruction(void) {
    fprintf(traceFile,"%04X WP=%04X ST=%04X %llu\n",tms9995.pc,tms9995.wp,tms9995.st,(unsigned long long)tms9995.totalCycles);
}

void TI8TestClose(void) {
    if (soundFile != NULL) { _WavHeader(soundFile,SOUND_RATE,soundSamples);fclose(soundFile); }
    if (traceFile != NULL) fclose(traceFile);
}

#endif
