// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      sound.c
//      Purpose :   Sound output for the runtime, using SDL 3 : the machine's sound source (output_module.h),
//                  played through an SDL audio stream.
//      Date :      7th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk)
//
// *******************************************************************************************
// *******************************************************************************************

#include <runtime.h>
#include "output_module.h"
#include "sound_module_local.h"

#define RUNTIME_SAMPLE_RATE (44100)

static SDL_AudioStream *audioStream = NULL;

/**
 * @brief      Called by SDL (on its audio thread) when it wants more samples.
 *
 * @param      userdata          unused
 * @param      stream            The stream to fill
 * @param[in]  additionalAmount  Bytes wanted now
 * @param[in]  totalAmount       unused
 */
static void SDLCALL _SOUNDCallback(void *userdata,SDL_AudioStream *stream,int additionalAmount,int totalAmount) {
    int16_t buffer[512*2];                                                          // Left and right, interleaved
    int samples = additionalAmount / (2 * sizeof(int16_t));
    while (samples > 0) {
        int count = samples < 512 ? samples : 512;
        for (int i = 0;i < count;i++) {
            OUTSoundGetSample(&buffer[i*2],&buffer[i*2+1]);
            _SNDSampleMix(&buffer[i*2],&buffer[i*2+1]);                             // Any samples and beep, over it.
            _SNDBeepMix(&buffer[i*2],&buffer[i*2+1]);
        }
        SDL_PutAudioStreamData(stream,buffer,count * 2 * sizeof(int16_t));
        samples -= count;
    }
}

/**
 * @brief      Open the sound device (paused)
 */
void SOUNDOpen(void) {
    SDL_AudioSpec spec;
    SDL_zero(spec);
    spec.format = SDL_AUDIO_S16;                                                    // 16 bit stereo, SDL converts it for the device.
    spec.channels = 2;
    spec.freq = RUNTIME_SAMPLE_RATE;
    audioStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,_SOUNDCallback,NULL);
    if (audioStream == NULL) {
        printf("Failed to open audio: %s\n",SDL_GetError());                        // Carry on without sound.
    }
}

/**
 * @brief      Close the sound device
 */
void SOUNDClose(void) {
    if (audioStream != NULL) SDL_DestroyAudioStream(audioStream);
    audioStream = NULL;
}

/**
 * @brief      Start playing audio
 */
void SOUNDPlay(void) {
    if (audioStream != NULL) SDL_ResumeAudioStreamDevice(audioStream);
}

/**
 * @brief      Stop playing audio
 */
void SOUNDStop(void) {
    if (audioStream != NULL) SDL_PauseAudioStreamDevice(audioStream);
}

/**
 * @brief      Get the sample rate
 *
 * @return     Sample rate in Hz
 */
int SNDGetSampleFrequency(void) {
    return RUNTIME_SAMPLE_RATE;
}

/**
 * @brief      Initialise the sound system : SYSOpen() has opened the device, so this just
 *             resets the sound source.
 */
void SNDInitialise(void) {
    OUTSoundReset();
    OUTSoundSetSampleRate(RUNTIME_SAMPLE_RATE);
}

/**
 * @brief      A microsecond clock.
 */
uint32_t _SNDMicroseconds(void) {
    return (uint32_t)(SDL_GetTicksNS() / 1000);
}

/**
 * @brief      Set the output volume : the PC's own volume control is used.
 *
 * @param[in]  volume  0 (silent) to 100
 */
void SNDSetVolume(int volume) {
}

//
//      -wav <file> : headless, the sound is made a frame at a time and written to a WAV
//      file (16 bit stereo, 44.1kHz), instead of being played.
//
static FILE *wavFile = NULL;
static uint32_t wavSamples = 0;

/**
 * @brief      Write a little endian value to the WAV file.
 */
static void _SOUNDWavWrite(uint32_t value,int bytes) {
    for (int i = 0;i < bytes;i++) fputc((value >> (i * 8)) & 0xFF,wavFile);
}

/**
 * @brief      Write the WAV header (again, at the end, with the sizes).
 */
static void _SOUNDWavHeader(void) {
    fseek(wavFile,0,SEEK_SET);
    fwrite("RIFF",1,4,wavFile);_SOUNDWavWrite(36 + wavSamples * 4,4);
    fwrite("WAVEfmt ",1,8,wavFile);_SOUNDWavWrite(16,4);
    _SOUNDWavWrite(1,2);_SOUNDWavWrite(2,2);                                        // PCM, stereo
    _SOUNDWavWrite(RUNTIME_SAMPLE_RATE,4);_SOUNDWavWrite(RUNTIME_SAMPLE_RATE * 4,4);
    _SOUNDWavWrite(4,2);_SOUNDWavWrite(16,2);
    fwrite("data",1,4,wavFile);_SOUNDWavWrite(wavSamples * 4,4);
}

/**
 * @brief      Start recording the sound to a WAV file.
 */
void SOUNDWavOpen(const char *fileName) {
    wavFile = fopen(fileName,"wb");
    if (wavFile == NULL) { printf("Can't create %s\n",fileName);return; }
    wavSamples = 0;
    _SOUNDWavHeader();
}

/**
 * @brief      Record a frame's sound (1/60s).
 */
void SOUNDWavFrame(void) {
    if (wavFile == NULL) return;
    for (int i = 0;i < RUNTIME_SAMPLE_RATE / 60;i++) {
        int16_t l = 0,r = 0;
        OUTSoundGetSample(&l,&r);
        _SOUNDWavWrite((uint16_t)l,2);_SOUNDWavWrite((uint16_t)r,2);
        wavSamples++;
    }
}

/**
 * @brief      Finish the WAV file.
 */
void SOUNDWavClose(void) {
    if (wavFile == NULL) return;
    _SOUNDWavHeader();
    fclose(wavFile);
    wavFile = NULL;
}
