// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ti8_sound.c
//      Purpose :   The TI-99/8's sound : the SN76496 and the speech, mixed.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      AUDRun() is called as the machine runs, and makes the samples, into a ring buffer. _Render() is called by the
//      sound output (its own task), and takes them out. One writes the write index and the other the read index, so no
//      lock is needed. If it is full, as it is when running faster than real, samples are lost.
//

#include "ti8_local.h"
#include "sound_module.h"

#define BUFFER_SIZE     (4096)                                                      // Samples : about 90ms
#define TEST_RATE       (44100)

static int16_t buffer[BUFFER_SIZE];
static volatile int readIndex = 0,writeIndex = 0;
static int16_t lastSample = 0;
static int rate = TEST_RATE;
static uint64_t sampleClock = 0;                                                    // Cycles x the rate, towards the CPU's clock

static void _Write(uint16_t address,uint8_t data) { SN76Write(data); }

/**
 * @brief      The sound source. The last sample is repeated if there aren't enough.
 */
static void _Render(int16_t *stereo,int frames) {
    for (int i = 0;i < frames;i++) {
        if (readIndex != writeIndex) {
            lastSample = buffer[readIndex];
            readIndex = (readIndex + 1) % BUFFER_SIZE;
        }
        stereo[i * 2] = stereo[i * 2 + 1] = lastSample;
    }
}

void AUDReset(void) {
    MEMSetDevice(MEMD_SOUND,NULL,_Write);
    rate = SNDGetSampleFrequency();
    #ifdef RUNTIME
    if (TI8TestIsRecording()) rate = TEST_RATE;                                     // (A file has the samples, not the output.)
    #endif
    SN76Reset();SN76SetSampleRate(rate);TMS52SetSampleRate(rate);
    #ifdef RUNTIME
    if (TI8TestIsRecording()) return;
    #endif
    SNDSetSource(_Render);
}

/**
 * @brief      Make the samples for some of the CPU's cycles.
 */
void AUDRun(int cycles) {
    sampleClock += (uint64_t)cycles * rate;
    while (sampleClock >= TI8_CLOCK_HZ) {
        sampleClock -= TI8_CLOCK_HZ;
        int32_t s = SN76GetSample() + TMS52GetSample();
        s = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
        #ifdef RUNTIME
        if (TI8TestIsRecording()) { TI8TestSample(s);continue; }
        #endif
        const int next = (writeIndex + 1) % BUFFER_SIZE;
        if (next != readIndex) { buffer[writeIndex] = s;writeIndex = next; }
    }
}
