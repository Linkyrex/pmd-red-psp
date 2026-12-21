/* Sound: the driver makes one block per frame at its own rate; a thread hands
 * them to the PSP, whose converter takes that rate as it is. */
#include <pspkernel.h>
#include <pspaudio.h>
#include <string.h>
#include "port/core/port.h"
#include "psp_port.h"

#define RING 8192 /* samples, a power of two */
#define BLOCK 512
static int16_t sRing[RING][2];
static volatile unsigned sIn, sOut;
static uint32_t sPhase; /* 16.16 position between two input samples */
static volatile uint32_t sStep;
int gPspVolume = 0x8000;

void Backend_QueueAudio(const int16_t *stereo, int count, int rate)
{
    sStep = (uint32_t)(((uint64_t)rate << 16) / 44100);
    if (sIn - sOut + count > RING)
        return; /* faster than it plays */
    for (int i = 0; i < count; i++) {
        sRing[(sIn + i) % RING][0] = stereo[i * 2];
        sRing[(sIn + i) % RING][1] = stereo[i * 2 + 1];
    }
    sIn += count;
}

static int AudioThread(SceSize args, void *argp)
{
    static int16_t out[2][BLOCK][2] __attribute__((aligned(64)));
    static int16_t last[2];
    int b = 0, playing = 0;
    (void)args; (void)argp;
    Psp_InitThreadFloat();
    const int ch = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, BLOCK, PSP_AUDIO_FORMAT_STEREO);
    if (ch < 0) {
        Backend_Log("audio: %08x", ch);
        return 0;
    }
    for (;;) {
        int16_t(*o)[2] = out[b ^= 1];
        unsigned have = sIn - sOut, pos = sOut;
        uint32_t phase = sPhase;
        const uint32_t step = sStep;
        if (!playing)
            playing = have >= 600; /* two frames ahead before it starts */
        for (int i = 0; i < BLOCK; i++) {
            if (playing && have < 2)
                playing = 0;
            if (playing) {
                const int16_t *p = sRing[pos % RING], *q = sRing[(pos + 1) % RING];
                last[0] = p[0] + ((q[0] - p[0]) * (int)(phase >> 1) >> 15);
                last[1] = p[1] + ((q[1] - p[1]) * (int)(phase >> 1) >> 15);
                phase += step;
                pos += phase >> 16;
                have -= phase >> 16;
                phase &= 0xFFFF;
            }
            else { /* nothing to play: fade out, no click */
                last[0] -= last[0] / 64;
                last[1] -= last[1] / 64;
            }
            o[i][0] = last[0];
            o[i][1] = last[1];
        }
        sPhase = phase;
        sOut = pos;
        sceAudioOutputBlocking(ch, gPspVolume, o);
    }
    return 0;
}

void Psp_AudioStart(void)
{
    SceUID t = sceKernelCreateThread("sound", AudioThread, 0x16, 0x4000, THREAD_ATTR_VFPU, NULL);
    if (t >= 0)
        sceKernelStartThread(t, 0, NULL);
}
