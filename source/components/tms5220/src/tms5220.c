// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      tms5220.c
//      Purpose :   The TMS5200 / TMS5220 speech synthesizer and its TMS6100 style speech ROM.
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from TI's TMS 5220 Voice Synthesis Processor Data Manual (1981, WHTech) and
//      the TMS5220C and TMS6100 manuals ; its coding table (energy, pitch, K1-K10) is the
//      one used here. The 99/8's chip is a TMS5200 type (the 4A's) : its pitch table is
//      said to differ a little, which is not known here, so the TMS5220's is used.
//
//      Commands (bits 6-4 of a byte written, when not speaking external) :
//          $10 Read Byte       the next read gives the byte at the ROM address (its first
//                              bit in bit 7), and the address moves on.
//          $30 Read and Branch the address becomes the 14 bits held at it.
//          $4n Load Address    a nibble of the address : five, the lowest first.
//          $50 Speak           speak from the ROM at the address.
//          $60 Speak External  bytes written now go into the 16 byte FIFO and are spoken,
//                              until a stop frame, or the FIFO runs empty.
//          $70 Reset           stop.
//      Status (read) : $80 TS talking, $40 BL the FIFO under half full, $20 BE it is empty.
//
//      The ROM file holds each byte as the chip reads it serially : bit 0 first. A frame's
//      fields are made from the bits first bit highest. The FIFO's bytes are read the same
//      way, bit 0 first (Extended BASIC II's SPGET reverses the bits of what Read Byte gives
//      to make speech data the CPU can send).
//
//      A frame is 25ms, 200 samples : energy (4 bits : 0 silence, 15 stop), repeat (1),
//      pitch (6 : 0 unvoiced), then unless repeated K1-K4 (5,5,4,4) and, if voiced, K5-K10
//      (4,4,4,3,3,3). The values move from the last frame's to the new frame's in 8 steps of
//      25 samples (at once, when speech starts or stops, or changes between voiced and
//      unvoiced). Voiced, the source is a chirp repeated each pitch period ; unvoiced, noise.
//      It is scaled by the energy and goes through a ten stage lattice filter.
//
//      The chip's chirp (its excitation pulse) is in its ROM and is not in the manuals : the
//      one here is made up, a pulse with a little ringing, the same length (41 samples).
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "tms5220_module.h"

#define FRAME_SAMPLES   (200)                                                       // 25ms at 8kHz.
#define STEP_SAMPLES    (25)                                                        // An interpolation step.
#define FIFO_SIZE       (16)
#define BUFFER_SIZE     (4096)                                                      // Samples made, not yet output.

#define S_TALK          (0x80)
#define S_LOW           (0x40)
#define S_EMPTY         (0x20)

// *******************************************************************************************
//
//                              The coding table (the data manual's)
//
// *******************************************************************************************

static const uint16_t energyTable[16] = {
    0,52,87,123,174,246,348,491,694,981,1385,1957,2764,3904,5514,7789
};

static const uint8_t pitchTable[64] = {
    0,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,
    44,46,48,50,52,53,56,58,60,62,65,68,70,72,76,78,80,84,86,91,94,98,101,105,109,114,118,
    122,127,132,137,142,148,153,159
};

static const float k1Table[32] = {
    -0.97850f,-0.97270f,-0.97070f,-0.96680f,-0.96290f,-0.95900f,-0.95310f,-0.94140f,
    -0.93360f,-0.92580f,-0.91600f,-0.90620f,-0.89650f,-0.88280f,-0.86910f,-0.85350f,
    -0.80420f,-0.74058f,-0.66019f,-0.56116f,-0.44296f,-0.30706f,-0.15735f,-0.00005f,
     0.15725f, 0.30696f, 0.44288f, 0.56109f, 0.66013f, 0.74054f, 0.80416f, 0.85350f
};

static const float k2Table[32] = {
    -0.64000f,-0.58999f,-0.53500f,-0.47507f,-0.41039f,-0.34129f,-0.26830f,-0.19209f,
    -0.11350f,-0.03345f, 0.04702f, 0.12690f, 0.20515f, 0.28087f, 0.35325f, 0.42163f,
     0.48553f, 0.54464f, 0.59878f, 0.64796f, 0.69227f, 0.73190f, 0.76714f, 0.79828f,
     0.82567f, 0.84965f, 0.87057f, 0.88875f, 0.90451f, 0.91813f, 0.92988f, 0.98830f
};

static const float k3to7Table[5][16] = {
    { -0.86000f,-0.75467f,-0.64933f,-0.54400f,-0.43867f,-0.33333f,-0.22800f,-0.12267f,
      -0.01733f, 0.08800f, 0.19333f, 0.29867f, 0.40400f, 0.50933f, 0.61467f, 0.72000f },
    { -0.64000f,-0.53145f,-0.42289f,-0.31434f,-0.20579f,-0.09723f, 0.01132f, 0.11987f,
       0.22843f, 0.33698f, 0.44553f, 0.55409f, 0.66264f, 0.77119f, 0.87975f, 0.98830f },
    { -0.64000f,-0.54933f,-0.45867f,-0.36800f,-0.27733f,-0.18667f,-0.09600f,-0.00533f,
       0.08533f, 0.17600f, 0.26667f, 0.35733f, 0.44800f, 0.53867f, 0.62933f, 0.72000f },
    { -0.50000f,-0.41333f,-0.32667f,-0.24000f,-0.15333f,-0.06667f, 0.02000f, 0.10667f,
       0.19333f, 0.28000f, 0.36667f, 0.45333f, 0.54000f, 0.62667f, 0.71333f, 0.80000f },
    { -0.60000f,-0.50667f,-0.41333f,-0.32000f,-0.22667f,-0.13333f,-0.04000f, 0.05333f,
       0.14667f, 0.24000f, 0.33333f, 0.42667f, 0.52000f, 0.61333f, 0.70667f, 0.80000f },
};

static const float k8to10Table[3][8] = {
    { -0.50000f,-0.31429f,-0.12857f, 0.05714f, 0.24286f, 0.42857f, 0.61429f, 0.80000f },
    { -0.50000f,-0.34286f,-0.18571f,-0.02857f, 0.12857f, 0.28571f, 0.44286f, 0.60000f },
    { -0.40000f,-0.25714f,-0.11429f, 0.02857f, 0.17143f, 0.31429f, 0.45714f, 0.60000f },
};

//
//      The chirp : made up (see above), 41 samples, peak 1.
//
#define CHIRP_LENGTH    (41)
static const float chirp[CHIRP_LENGTH] = {
     0.00f, 0.35f, 0.80f, 1.00f, 0.85f, 0.45f, 0.00f,-0.35f,-0.55f,-0.55f,-0.40f,-0.18f,
     0.02f, 0.16f, 0.22f, 0.20f, 0.13f, 0.04f,-0.04f,-0.09f,-0.10f,-0.08f,-0.04f, 0.00f,
     0.03f, 0.05f, 0.05f, 0.04f, 0.02f, 0.00f,-0.01f,-0.02f,-0.02f,-0.02f,-0.01f, 0.00f,
     0.00f, 0.01f, 0.01f, 0.00f, 0.00f
};

#define NOISE_LEVEL     (0.25f)                                                     // Unvoiced source, either sign.
#define OUTPUT_SCALE    (0.75f)                                                     // Filter output to the samples.

// *******************************************************************************************
//
//                                          State
//
// *******************************************************************************************

typedef struct _Parameters {
    float energy,pitch;
    float k[10];
} PARAMETERS;

static const uint8_t *rom = NULL;                                                   // The speech ROM.
static uint32_t romSize = 0;
static uint32_t address;                                                            // Its address,
static int bitPosition;                                                             // and the next bit there.
static int nibbleCount;                                                             // Load Address nibbles so far.

static uint8_t fifo[FIFO_SIZE];                                                     // Speak External's FIFO :
static int fifoHead,fifoCount,fifoBit;                                              // the next byte, the count, its bit.
static bool external;                                                               // Speaking external,
static bool externalWaiting;                                                        // not started yet,
static int waitSamples;                                                             // for this long.

static bool talking;                                                                // Talk status.
static bool stopping;                                                               // The stop frame is being spoken.
static bool readPending;                                                            // The next read is Read Byte's.
static uint8_t readData;
static bool underrun;                                                               // The FIFO ran out in a frame.

static PARAMETERS current,start,target;                                             // Now, the frame's start and end.
static bool jump;                                                                   // No interpolation this frame.
static int frameSample;                                                             // 0-199 in the frame.
static int pitchCount;                                                              // Samples into the pitch period.
static uint16_t noise = 0x1FFF;                                                     // Noise shift register.
static float back[11];                                                              // The lattice's backward values.
static uint32_t frameCount;

static int16_t buffer[BUFFER_SIZE];                                                 // Samples made, at 8kHz,
static volatile uint32_t bufferIn,bufferOut;                                        // in and out (counts).
static uint32_t outputStep = 65536,outputPhase;                                     // 8kHz samples an output sample.

// *******************************************************************************************
//
//                                      The speech ROM
//
// *******************************************************************************************

/**
 * @return     The ROM byte at a, as dumped (0 past its end).
 */
static uint8_t _ROMByte(uint32_t a) {
    return (rom != NULL && a < romSize) ? rom[a] : 0;
}

/**
 * @return     A byte as the CPU sees it : its first bit (bit 0) highest.
 */
static uint8_t _Reverse(uint8_t b) {
    b = (uint8_t)((b >> 4) | (b << 4));
    b = (uint8_t)(((b & 0xCC) >> 2) | ((b & 0x33) << 2));
    return (uint8_t)(((b & 0xAA) >> 1) | ((b & 0x55) << 1));
}

/**
 * @return     The next bit of the speech data : from the FIFO speaking external, else the ROM.
 */
static int _Bit(void) {
    int b;
    if (external) {
        if (fifoCount == 0) { underrun = true;return 0; }
        b = (fifo[fifoHead] >> fifoBit) & 1;
        if (++fifoBit == 8) { fifoBit = 0;fifoHead = (fifoHead + 1) % FIFO_SIZE;fifoCount--; }
        return b;
    }
    b = (_ROMByte(address) >> bitPosition) & 1;
    if (++bitPosition == 8) { bitPosition = 0;address++; }
    return b;
}

/**
 * @return     The next n bits, the first highest.
 */
static int _Bits(int n) {
    int v = 0;
    while (n-- > 0) v = (v << 1) | _Bit();
    return v;
}

// *******************************************************************************************
//
//                                          Frames
//
// *******************************************************************************************

/**
 * @brief      Stop talking, quietly.
 */
static void _Stop(void) {
    talking = stopping = external = externalWaiting = false;
    memset(&current,0,sizeof(current));
    memset(back,0,sizeof(back));
}

/**
 * @brief      Read the next frame into target, and set how the values get there.
 */
static void _NextFrame(void) {
    start = current;
    if (stopping) { _Stop();return; }                                               // The stop frame is done.
    bool wasSilent = current.energy == 0,wasVoiced = current.pitch != 0;
    underrun = false;
    int e = _Bits(4);
    if (e == 15 || underrun) {                                                      // Stop : fade over a frame.
        target.energy = 0;
        stopping = true;
    } else if (e == 0) {                                                            // Silence.
        target.energy = 0;
    } else {
        bool repeat = _Bits(1) != 0;
        int p = _Bits(6);
        target.energy = energyTable[e];target.pitch = pitchTable[p];
        if (!repeat) {
            target.k[0] = k1Table[_Bits(5)];
            target.k[1] = k2Table[_Bits(5)];
            target.k[2] = k3to7Table[0][_Bits(4)];
            target.k[3] = k3to7Table[1][_Bits(4)];
            if (p != 0) {
                for (int i = 2;i < 5;i++) target.k[2+i] = k3to7Table[i][_Bits(4)];
                for (int i = 0;i < 3;i++) target.k[7+i] = k8to10Table[i][_Bits(3)];
            } else {
                for (int i = 4;i < 10;i++) target.k[i] = 0;
            }
        }
        if (underrun) { target.energy = 0;stopping = true; }                        // Ran out part way.
    }
    frameCount++;
    if (target.energy == 0) {                                                       // To silence : only the energy
        float energy = target.energy;                                               // fades.
        target = current;target.energy = energy;
        jump = false;
    } else {                                                                        // From silence, or voiced to
        jump = wasSilent || wasVoiced != (target.pitch != 0);                       // unvoiced : at once.
    }
}

/**
 * @brief      Move the values a step (0-7) towards the frame's target.
 */
static void _Interpolate(int step) {
    float f = (float)(step + 1) / 8.0f;
    if (jump) { current = target;return; }
    current.energy = start.energy + (target.energy - start.energy) * f;
    current.pitch = start.pitch + (target.pitch - start.pitch) * f;
    for (int i = 0;i < 10;i++) current.k[i] = start.k[i] + (target.k[i] - start.k[i]) * f;
}

/**
 * @return     The next sample of speech (silence if not talking).
 */
static int16_t _Sample(void) {
    if (externalWaiting) {                                                          // Speak External : talk when the
        if (fifoCount >= 9 || (fifoCount > 0 && ++waitSamples > FRAME_SAMPLES)) {   // FIFO is past half, or the CPU
            externalWaiting = false;talking = true;frameSample = 0;                 // has stopped sending.
        }
    }
    if (!talking) return 0;
    if (frameSample % STEP_SAMPLES == 0) {
        if (frameSample == 0) _NextFrame();
        if (!talking) return 0;
        _Interpolate(frameSample / STEP_SAMPLES);
    }
    if (++frameSample == FRAME_SAMPLES) frameSample = 0;

    float source;
    if (target.pitch == 0) {                                                        // Unvoiced : noise.
        int bit = ((noise >> 0) ^ (noise >> 1) ^ (noise >> 3) ^ (noise >> 12)) & 1;
        noise = (uint16_t)(((noise >> 1) | (bit << 12)) & 0x1FFF);
        source = (noise & 1) ? NOISE_LEVEL : -NOISE_LEVEL;
    } else {                                                                        // Voiced : the chirp each period.
        int period = (int)(current.pitch + 0.5f);
        if (pitchCount >= period) pitchCount = 0;
        source = (pitchCount < CHIRP_LENGTH) ? chirp[pitchCount] : 0.0f;
        pitchCount++;
    }
    float f = source * current.energy;                                              // The lattice filter.
    for (int i = 9;i >= 0;i--) {
        f -= current.k[i] * back[i];
        back[i+1] = back[i] + current.k[i] * f;
    }
    back[0] = f;
    f *= OUTPUT_SCALE;
    if (f > 32767.0f) f = 32767.0f;
    if (f < -32768.0f) f = -32768.0f;
    return (int16_t)f;
}

// *******************************************************************************************
//
//                                      The CPU's side
//
// *******************************************************************************************

void TMS52SetROM(const uint8_t *data,uint32_t size) {
    rom = data;romSize = size;
}

void TMS52Reset(void) {
    _Stop();
    address = 0;bitPosition = 0;nibbleCount = 0;
    fifoHead = fifoCount = fifoBit = 0;
    readPending = false;
    memset(&target,0,sizeof(target));
    frameSample = pitchCount = 0;
    frameCount = 0;
}

/**
 * @brief      A byte written by the CPU : a command, or speech data when speaking external.
 */
void TMS52Write(uint8_t data) {
    if (external) {                                                                 // Speech data, into the FIFO.
        if (fifoCount < FIFO_SIZE) {
            fifo[(fifoHead + fifoCount) % FIFO_SIZE] = data;
            fifoCount++;
        }
        return;
    }
    if ((data & 0x70) != 0x40) nibbleCount = 0;
    switch (data & 0x70) {
        case 0x10:                                                                  // Read Byte.
            readData = _Reverse(_ROMByte(address));
            address++;bitPosition = 0;
            readPending = true;
            break;
        case 0x30: {                                                                // Read and Branch.
            uint32_t a = ((uint32_t)(_Reverse(_ROMByte(address)) & 0x3F) << 8) | _Reverse(_ROMByte(address + 1));
            address = (address & ~0x3FFFu) | a;bitPosition = 0;
            break;
        }
        case 0x40:                                                                  // Load Address : a nibble.
            if (nibbleCount < 5) {
                int shift = 4 * nibbleCount++;
                address = (address & ~(0xFu << shift)) | ((uint32_t)(data & 0x0F) << shift);
            }
            bitPosition = 0;
            break;
        case 0x50:                                                                  // Speak.
            _Stop();
            memset(&target,0,sizeof(target));
            talking = true;frameSample = 0;pitchCount = 0;
            break;
        case 0x60:                                                                  // Speak External.
            _Stop();
            memset(&target,0,sizeof(target));
            fifoHead = fifoCount = fifoBit = 0;
            external = externalWaiting = true;waitSamples = 0;
            pitchCount = 0;
            break;
        case 0x70:                                                                  // Reset.
            _Stop();
            fifoHead = fifoCount = fifoBit = 0;
            break;
    }
}

/**
 * @return     A byte read by the CPU : Read Byte's, once, or the status.
 */
uint8_t TMS52Read(void) {
    if (readPending) { readPending = false;return readData; }
    uint8_t s = 0;
    if (talking || externalWaiting) s |= S_TALK;
    if (fifoCount < FIFO_SIZE / 2) s |= S_LOW;
    if (fifoCount == 0) s |= S_EMPTY;
    return s;
}

bool TMS52Talking(void) {
    return talking || externalWaiting;
}

uint32_t TMS52Frames(void) {
    return frameCount;
}

// *******************************************************************************************
//
//                                      The output
//
// *******************************************************************************************

/**
 * @brief      Make samples (the machine's time) into the buffer : dropped if it is full.
 */
void TMS52Run(int samples) {
    while (samples-- > 0) {
        int16_t s = _Sample();
        if (bufferIn - bufferOut < BUFFER_SIZE) {
            buffer[bufferIn % BUFFER_SIZE] = s;
            bufferIn++;
        }
    }
}

void TMS52SetSampleRate(int rate) {
    outputStep = (uint32_t)(((uint64_t)TMS52_RATE << 16) / (rate > 0 ? rate : TMS52_RATE));
    outputPhase = 0;
}

/**
 * @return     The next output sample, from the buffer (silence when it is empty).
 */
int16_t TMS52GetSample(void) {
    if (bufferIn == bufferOut) return 0;
    int16_t s = buffer[bufferOut % BUFFER_SIZE];
    outputPhase += outputStep;
    while (outputPhase >= 65536) {
        outputPhase -= 65536;
        if (bufferIn != bufferOut) bufferOut++;
    }
    return s;
}
