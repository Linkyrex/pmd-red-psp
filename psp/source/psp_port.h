#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    uint64_t busy, game, draw, present, ge;
    unsigned gameMax, drawMax, busyMax, frames, skipped, software;
} PspPerf;
extern PspPerf gPspPerf;
extern unsigned gPspTicks;       /* game frames since the start */
extern uint64_t gPspFrameStart;  /* when this frame's work began, microseconds */
extern int gPspVolume;           /* 0 to 0x8000 */
void Backend_Log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void Psp_InitThreadFloat(void);
void Psp_LogFlush(void);
void Psp_RequestExit(void);
void Psp_SaveTick(void);
void Psp_AudioStart(void);

void Ge_Start(void);
void Ge_SetColors(int on, float saturation, float contrast, float brightness);
void Ge_Software(const uint16_t *frame, int stride, int w, int h);
void Ge_List(const void *list);
void Ge_Redraw(void); /* the last picture again, for the menu */
const uint16_t *Ge_Shown(void);

/* psp_game.c: compiled like game code */
void Game_FixConfig(void);  /* settings the PSP decides */
void Game_SetView(int view);
bool Game_ViewTick(void);   /* applies a new view once the game allows it */

extern int gTestCompare;
void Test_Input(uint32_t *buttons);
void Test_Compare(const void *list, unsigned tick);
void Test_CompareStart(void);
void Test_Picture(unsigned tick);
extern unsigned gTestLayers;
