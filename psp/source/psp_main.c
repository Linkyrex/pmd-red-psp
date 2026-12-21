/* The platform side of the port core's interface (port/core/port.h) for the PSP. */
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspfpu.h>
#include <pspgu.h>
#include <psppower.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/core/port.h"
#include "port/core/gpulist.h"
#include "psp_port.h"
#include "settings.h"
#include "overlay.h"
#include "../buttons/buttons.h"

PSP_MODULE_INFO("PMDRedPSP", PSP_MODULE_USER, 0, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_MAIN_THREAD_STACK_SIZE_KB(512);
PSP_MAIN_THREAD_PRIORITY(0x20);
PSP_HEAP_SIZE_KB(-1024);

const int Backend_Version19_UpdateRepoIfMissing = 19;
const char gPortBuildStamp[] = "psp";
void AgbMain(void);

/* ---- Log ---------------------------------------------------------------- */

static char sLogBuf[4096];
static int sLogLen;
static bool sFailed;

void Psp_LogFlush(void)
{
    if (!gPsp.log && !sFailed)
        sLogLen = 0;
    if (sLogLen == 0)
        return;
    SceUID f = sceIoOpen("pmd.log", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (f >= 0) {
        sceIoWrite(f, sLogBuf, sLogLen);
        sceIoClose(f);
    }
    sLogLen = 0;
}

void Backend_Log(const char *fmt, ...)
{
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    if (n > (int)sizeof(line) - 2)
        n = sizeof(line) - 2;
    line[n++] = '\n';
    sceIoWrite(1, line, n);
    if (sLogLen + n > (int)sizeof(sLogBuf))
        Psp_LogFlush();
    memcpy(sLogBuf + sLogLen, line, n);
    sLogLen += n;
}

/* ---- Start and end ------------------------------------------------------ */

static volatile int sExit;
static void FlushSave(void);
static void StopButtons(void);

static int ExitCallback(int a, int b, void *c) { (void)a; (void)b; (void)c; sExit = 1; return 0; }
static int CallbackThread(SceSize args, void *argp)
{
    (void)args; (void)argp;
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", ExitCallback, NULL));
    sceKernelSleepThreadCB();
    return 0;
}

void Psp_RequestExit(void) { sExit = 1; }

static void Quit(void)
{
    FlushSave();
    StopButtons();
    Backend_Log("closed");
    Psp_LogFlush();
    sceKernelExitGame();
    sceKernelSleepThread();
}

/* Threads start with float traps on: 0/0 or a denormal would end the program. */
void Psp_InitThreadFloat(void)
{
    pspFpuSetEnable(0);
    pspFpuSetFS(1);
}

void Backend_Fatal(const char *msg)
{
    sFailed = true;
    Backend_Log("FATAL: %s", msg);
    Psp_LogFlush();
    sceGuTerm();
    pspDebugScreenInit();
    pspDebugScreenPrintf("%s\n\nHOME = quit\n", msg);
    while (!sExit)
        sceKernelDelayThread(100000);
    sceKernelExitGame();
    for (;;)
        sceKernelSleepThread();
}

/* The game's tables, pictures and songs are not in the EBOOT (the system
 * loads that into memory a second time): they are read to their place here. */
extern unsigned char __gamedata_start[], __gamedata_end[];
static void LoadGameData(void)
{
    const uint32_t size = __gamedata_end - __gamedata_start;
    SceUID f = sceIoOpen("game.dat", PSP_O_RDONLY, 0777);
    uint32_t done = 0;
    const uint64_t t = sceKernelGetSystemTimeWide();
    while (f >= 0 && done < size) {
        const uint32_t part = size - done < 0x100000 ? size - done : 0x100000;
        if (sceIoRead(f, __gamedata_start + done, part) != (int)part)
            break;
        done += part;
    }
    if (f >= 0)
        sceIoClose(f);
    if (done != size)
        Backend_Fatal("game.dat is missing or damaged.");
    sceKernelDcacheWritebackAll();
    Backend_Log("game.dat: %u KB in %u ms", (unsigned)(size / 1024), (unsigned)((sceKernelGetSystemTimeWide() - t) / 1000));
}

/* ---- Picture ------------------------------------------------------------ */

static bool sDrawn; /* this frame has a new picture */
static int sSoftware;
static unsigned sNextVcount;
#ifdef PMD_TEST
static unsigned sTick;
int gTestCompare;
#endif
PspPerf gPspPerf;
unsigned gPspTicks;
uint64_t gPspFrameStart;

void Backend_Present(const uint16_t *frame, int width, int height)
{
    extern int gPortFramed; /* a GBA-sized picture in the middle */
    if (frame == NULL)
        return; /* skipped: the last picture stays */
    const uint64_t t = sceKernelGetSystemTimeWide();
    if (gPortFramed)
        Ge_Software(frame + (height - GBA_H) / 2 * width + (width - GBA_W) / 2, width, GBA_W, GBA_H);
    else
        Ge_Software(frame, width, width, height);
    gPspPerf.software++;
    gPspPerf.present += sceKernelGetSystemTimeWide() - t;
    sDrawn = true;
}

int Backend_GpuListMode(void) { return sSoftware ? 0 : 3; }
/* A GBA-sized picture (menus, some scenes) comes with a border around it: not shown, the screen size decides */
void Backend_PresentList(const void *list, int w, int h, int ox, int oy)
{
    (void)w; (void)h; (void)ox; (void)oy;
    const uint64_t t = sceKernelGetSystemTimeWide();
    Ge_List(list);
    gPspPerf.present += sceKernelGetSystemTimeWide() - t;
    sDrawn = true;
#ifdef PMD_TEST
    if (gTestCompare) {
        Test_Compare(list, sTick);
        sNextVcount = sceDisplayGetVcount(); /* the time this takes is not the game's */
    }
#endif
}
void Backend_UploadList(const void *l) { (void)l; }
void Backend_DumpPicture(const uint16_t *px, int w, int h) { (void)px; (void)w; (void)h; }
int Backend_GameOnBottom(void) { return 0; }

/* ---- Frame pacing ------------------------------------------------------- */

static int sLate;

static bool Turbo(void);
/* The game asks before each picture: yes = leave this one out (at most two in a row) */
bool Backend_FrameLate(void) { return sLate || Turbo(); }

void Backend_Mark(int mark, int skipped)
{
    static uint64_t last;
    const uint64_t now = sceKernelGetSystemTimeWide();
    if (last != 0) {
        const uint32_t d = now - last;
        switch (mark) {
        case PORT_MARK_FRAME_START: gPspPerf.game += d; if (d > gPspPerf.gameMax) gPspPerf.gameMax = d; break;
        case PORT_MARK_DRAWN: gPspPerf.draw += d; if (d > gPspPerf.drawMax) gPspPerf.drawMax = d; gPspPerf.skipped += skipped; break;
        }
    }
    last = sceKernelGetSystemTimeWide();
}

static void Speed(void)
{
    static uint64_t last;
    const uint64_t end = sceKernelGetSystemTimeWide();
    const unsigned n = gPspPerf.frames, drawn = n - gPspPerf.skipped;
    if (gPsp.log) {
        Backend_Log("[perf] %u.%u frames/s, drawn %u/%u | busy %u us (max %u): describing %u (max %u) showing %u, waiting for the chip %u | software %u | %s free %u KB",
                    (unsigned)(n * 1000000ull / (end - last)), (unsigned)(n * 10000000ull / (end - last) % 10), drawn, n,
                    (unsigned)(gPspPerf.busy / n), gPspPerf.busyMax, (unsigned)(gPspPerf.draw / n), gPspPerf.drawMax,
                    (unsigned)(gPspPerf.present / n), (unsigned)(gPspPerf.ge / n), gPspPerf.software, Port_SceneName(),
                    (unsigned)(sceKernelTotalFreeMemSize() / 1024));
        extern unsigned gXbrzBlocks, gXbrzFiltered, gXbrzMicros;
        if (gXbrzBlocks && drawn) {
            Backend_Log("[xbrz] %u us/picture, %u of %u blocks filtered", gXbrzMicros / drawn, gXbrzFiltered / drawn, gXbrzBlocks / drawn);
            gXbrzBlocks = gXbrzFiltered = gXbrzMicros = 0;
        }
        Psp_LogFlush();
    }
    memset(&gPspPerf, 0, sizeof(gPspPerf));
    last = sceKernelGetSystemTimeWide();
}

static void Menu(void);
static void PollPad(void);
static bool sMenuWanted;

void Backend_EndFrame(void)
{
    const uint64_t t = sceKernelGetSystemTimeWide();
    if (gPspFrameStart) {
        const unsigned busy = t - gPspFrameStart;
        gPspPerf.busy += busy;
        if (busy > gPspPerf.busyMax) gPspPerf.busyMax = busy;
    }
    gPspTicks++;
    const unsigned now = sceDisplayGetVcount();
    if (Turbo() && !sDrawn)
        sNextVcount = now; /* frames without a picture don't wait */
    else {
        sLate = (int)(now - sNextVcount) > 0;
        if ((int)(now - sNextVcount) > 6)
            sNextVcount = now; /* loading: don't catch up */
        while ((int)(sceDisplayGetVcount() - sNextVcount) < 0)
            sceDisplayWaitVblankStart();
        sNextVcount++;
    }
    sDrawn = false;
    Psp_SaveTick();
    PollPad();
    if (sMenuWanted)
        Menu();
    if (sExit)
        Quit();
    Game_ViewTick();
    if (++gPspPerf.frames == 600)
        Speed();
    gPspFrameStart = sceKernelGetSystemTimeWide();
}

/* ---- Second core: there is none ------------------------------------------ */

void Backend_RunAsync(void (*fn)(void *), void *arg) { fn(arg); }
void Backend_WaitAsync(void) {}
bool Backend_AsyncDone(void) { return true; }
bool Backend_IsNew3DS(void) { return false; }

#ifdef PMD_TEST
/* autoplay.txt: "bot <frame>" (plays by itself from then on), "<frame> <frames> <hex buttons>", "shot <frame>", "end <frame>" */
typedef struct { unsigned at, len, buttons; } Event;
static Event sEvents[6000];
static int sEventCount = -1;
static unsigned sBotFrom, sBotTo = ~0u;
uint32_t Bot_Seed(void) { return 1; }
uint16_t Bot_Keys(uint16_t keys);

void Test_Input(uint32_t *buttons)
{
    if (sEventCount < 0) {
        char l[80];
        FILE *f = fopen("autoplay.txt", "r");
        sEventCount = 0;
        while (f && sEventCount < 6000 && fgets(l, sizeof(l), f)) {
            Event e = { 0, 0, 0 };
            if (sscanf(l, "shot %u", &e.at) == 1) e.buttons = 0xFFFFFFFF;
            else if (sscanf(l, "end %u", &e.at) == 1) e.buttons = 0xFFFFFFFE;
            else if (!strncmp(l, "software", 8)) { sSoftware = 1; continue; }
            else if (sscanf(l, "layers %x", &gTestLayers) == 1) continue;
            else if (!strncmp(l, "compare", 7)) { gTestCompare = 1; Test_CompareStart(); continue; }
            else if (sscanf(l, "bot %u %u", &sBotFrom, &sBotTo) >= 1) continue;
            else if (sscanf(l, "%u %u %x", &e.at, &e.len, &e.buttons) != 3) continue;
            sEvents[sEventCount++] = e;
        }
        if (f) fclose(f);
    }
    sTick++;
    for (int i = 0; i < sEventCount; i++) {
        const Event *e = &sEvents[i];
        if (e->buttons == 0xFFFFFFFF) {
            if (e->at != sTick) continue;
            Test_Picture(sTick);
            char n[32];
            sprintf(n, "shot%05u.raw", sTick);
            SceUID f = sceIoOpen(n, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
            for (int y = 0; y < 272; y++)
                sceIoWrite(f, Ge_Shown() + y * 512, 480 * 2);
            sceIoClose(f);
        }
        else if (e->buttons == 0xFFFFFFFE) {
            if (e->at == sTick) { Backend_Log("autoplay end"); sExit = 1; }
        }
        else if (sTick >= e->at && sTick < e->at + e->len)
            *buttons |= e->buttons;
    }
}
#endif

/* ---- Buttons ------------------------------------------------------------ */

/* The music-note button, through the kernel module buttons.prx. Without the
 * module everything else works; the menu then opens with L + R + Select. */
static SharedButtons sShared;
static SceUID sButtonModule = -1;
static void StartButtons(void)
{
    SharedButtons *arg = &sShared;
    int status = 0;
    sShared.run = 1;
    sShared.gameThread = sceKernelGetThreadId();
    sButtonModule = sceKernelLoadModule("buttons.prx", 0, NULL);
    const int r = sButtonModule < 0 ? sButtonModule : sceKernelStartModule(sButtonModule, sizeof(arg), &arg, &status, NULL);
    Backend_Log("buttons.prx: %08x", (unsigned)r);
}
static void StopButtons(void)
{
    int status = 0;
    sShared.run = 0;
    if (sButtonModule < 0)
        return;
    if (sceKernelStopModule(sButtonModule, 0, NULL, &status, NULL) >= 0)
        sceKernelUnloadModule(sButtonModule);
    sButtonModule = -1;
}

static SceCtrlData sPad = { .Lx = 128, .Ly = 128 };
static uint32_t sRawButtons, sSwallow;

static const uint32_t kTurbo[] = { 0, PSP_CTRL_SQUARE, PSP_CTRL_TRIANGLE };
static bool Turbo(void) { return sRawButtons & ~sSwallow & kTurbo[gPsp.fastForward]; }

static bool sNoteAlone;
/* Once per frame */
static void PollPad(void)
{
    static bool note;
    const uint32_t before = sRawButtons, combo = PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER | PSP_CTRL_SELECT;
    sceCtrlPeekBufferPositive(&sPad, 1);
    uint32_t b = sPad.Buttons | (sShared.buttons & PSP_CTRL_NOTE);
#ifdef PMD_TEST
    Test_Input(&b);
#endif
    /* Music note alone, on release: plugins use it together with other buttons. */
    const uint32_t others = b & 0xffff & ~(uint32_t)PSP_CTRL_NOTE;
    if (b & PSP_CTRL_NOTE) {
        if (!note)
            sNoteAlone = true;
        if (others)
            sNoteAlone = false;
        note = true;
    } else if (note) {
        note = false;
        sMenuWanted |= sNoteAlone;
    }
    if ((b & combo) == combo && (before & combo) != combo)
        sMenuWanted = true;
    sRawButtons = b;
    sSwallow &= b; /* buttons still held when the menu closes do not reach the game */
}

/* The game stands still; its last picture is drawn again with the new settings. */
static void Menu(void)
{
    const int view = gPsp.view;
    sMenuWanted = false;
    Menu_Open();
    do {
        Ge_Redraw();
        sceDisplayWaitVblankStart();
        PollPad();
        sMenuWanted = false;
        Menu_Input(sRawButtons);
        gPspFrameStart = sceKernelGetSystemTimeWide();
    } while (Menu_IsOpen() && !sExit);
    if (gPsp.view != view)
        Game_SetView(gPsp.view);
    Ge_Redraw(); /* without the menu */
    sSwallow = sRawButtons;
    sNoteAlone = false; /* letting go of the button that closed it does not open it again */
    sNextVcount = sceDisplayGetVcount() + 1;
    sLate = 0;
}

uint16_t Backend_PollKeys(void)
{
    static const struct { uint32_t psp; uint16_t key; } map[] = {
        { PSP_CTRL_CROSS, KEY_BIT_A }, { PSP_CTRL_CIRCLE, KEY_BIT_B }, { PSP_CTRL_SELECT, KEY_BIT_SELECT },
        { PSP_CTRL_START, KEY_BIT_START }, { PSP_CTRL_RIGHT, KEY_BIT_RIGHT }, { PSP_CTRL_LEFT, KEY_BIT_LEFT },
        { PSP_CTRL_UP, KEY_BIT_UP }, { PSP_CTRL_DOWN, KEY_BIT_DOWN }, { PSP_CTRL_RTRIGGER, KEY_BIT_R },
        { PSP_CTRL_LTRIGGER, KEY_BIT_L }, { PSP_CTRL_SQUARE, KEY_BIT_Y }, { PSP_CTRL_TRIANGLE, KEY_BIT_X },
    };
    const uint32_t b = sRawButtons & ~sSwallow & ~kTurbo[gPsp.fastForward];
    const int x = sPad.Lx - 128, y = sPad.Ly - 128;
    uint16_t k = 0;
    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (b & map[i].psp)
            k |= map[i].key;
    if (x * x + y * y > 48 * 48) {
        const int ax = abs(x), ay = abs(y);
        if (ax * 5 > ay * 2) k |= x > 0 ? KEY_BIT_RIGHT : KEY_BIT_LEFT;
        if (ay * 5 > ax * 2) k |= y > 0 ? KEY_BIT_DOWN : KEY_BIT_UP;
    }
    if ((k & (KEY_BIT_LEFT | KEY_BIT_RIGHT)) == (KEY_BIT_LEFT | KEY_BIT_RIGHT)) k &= ~(KEY_BIT_LEFT | KEY_BIT_RIGHT);
    if ((k & (KEY_BIT_UP | KEY_BIT_DOWN)) == (KEY_BIT_UP | KEY_BIT_DOWN)) k &= ~(KEY_BIT_UP | KEY_BIT_DOWN);
#ifdef PMD_TEST
    if (sBotFrom && sTick >= sBotFrom && sTick < sBotTo)
        k = Bot_Keys(k);
#endif
    return k;
}

/* ---- Files: all next to the EBOOT --------------------------------------- */

const char *Backend_AppDir(void) { return NULL; }
void *Backend_FileOpen(const char *name) { return fopen(name, "rb"); }
void Backend_FileClose(void *file) { if (file) fclose(file); }
uint32_t Backend_FileSize(void *file)
{
    fseek(file, 0, SEEK_END);
    return ftell(file);
}
bool Backend_FileRead(void *file, uint32_t offset, void *dest, uint32_t size)
{
    return fseek(file, offset, SEEK_SET) == 0 && fread(dest, 1, size, file) == size;
}
bool Backend_FileWrite(const char *name, const void *data, uint32_t size)
{
    FILE *f = fopen(name, "wb");
    if (!f)
        return false;
    const bool ok = fwrite(data, 1, size, f) == size;
    return fclose(f) == 0 && ok;
}
int Backend_DirList(const char *dir, PortDirEntry *out, int max)
{
    const SceUID d = sceIoDopen(dir);
    if (d < 0)
        return -1;
    SceIoDirent e;
    int n = 0;
    memset(&e, 0, sizeof(e));
    while (n < max && sceIoDread(d, &e) > 0) {
        if (strcmp(e.d_name, ".") != 0 && strcmp(e.d_name, "..") != 0) {
            snprintf(out[n].name, sizeof(out[n].name), "%s", e.d_name);
            out[n].isDir = FIO_S_ISDIR(e.d_stat.st_mode);
            n++;
        }
        memset(&e, 0, sizeof(e));
    }
    sceIoDclose(d);
    return n;
}
bool Backend_LoadConfig(uint8_t *data, uint32_t size) { (void)data; (void)size; return false; } /* config.ini through Backend_FileWrite */
void Backend_StoreConfig(const uint8_t *data, uint32_t size) { (void)data; (void)size; }

/* ---- Saves -------------------------------------------------------------- */

static int sSlot, sSaveTimer;
static const uint8_t *sSaveData;
static uint32_t sSaveSize;

static void SavePath(char *out, int slot, const char *ext) { sprintf(out, "pmd-red-%d.%s", slot + 1, ext); }

/* The game writes its save in many small pieces: the file once it is done.
 * A new file first, then the names change: a card pulled out meanwhile leaves one of them whole. */
static void FlushSave(void)
{
    char path[32], tmp[32], old[32];
    if (sSaveTimer == 0)
        return;
    sSaveTimer = 0;
    SavePath(path, sSlot, "sav");
    SavePath(tmp, sSlot, "tmp");
    SavePath(old, sSlot, "bak");
    if (!Backend_FileWrite(tmp, sSaveData, sSaveSize)) {
        Backend_Log("save: cannot write %s", tmp);
        return;
    }
    sceIoRemove(old);
    sceIoRename(path, old);
    const int r = sceIoRename(tmp, path);
    Backend_Log("save: %s %s", path, r < 0 ? "FAILED" : "written");
}
void Psp_SaveTick(void)
{
    if (sSaveTimer > 1 && --sSaveTimer == 1)
        FlushSave();
}
void Backend_SetSaveSlot(int slot)
{
    FlushSave();
    sSlot = slot < 0 || slot > 2 ? 0 : slot;
}
bool Backend_LoadSave(uint8_t *data, uint32_t size)
{
    static const char *const ext[] = { "sav", "bak" };
    for (int i = 0; i < 2; i++) {
        char path[32];
        SavePath(path, sSlot, ext[i]);
        void *f = Backend_FileOpen(path);
        if (f == NULL)
            continue;
        const bool ok = Backend_FileRead(f, 0, data, size);
        Backend_FileClose(f);
        Backend_Log("save: %s %s", path, ok ? "loaded" : "too short");
        if (ok)
            return true;
    }
    return false;
}
void Backend_StoreSave(const uint8_t *data, uint32_t size)
{
    sSaveData = data;
    sSaveSize = size;
    sSaveTimer = 20;
}


int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    Psp_InitThreadFloat();
    scePowerSetClockFrequency(333, 333, 166);
    sceIoRemove("pmd_old.log"); /* the log of the last start is kept: it may end in a crash */
    sceIoRename("pmd.log", "pmd_old.log");
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    SceUID t = sceKernelCreateThread("callbacks", CallbackThread, 0x11, 0x1000, 0, NULL);
    if (t >= 0)
        sceKernelStartThread(t, 0, NULL);
    Settings_Load();
    Ge_Start();
    Settings_Apply();
    StartButtons();
    Backend_Log("PMD Red PSP " PMD_VERSION ", free %u KB", (unsigned)(sceKernelTotalFreeMemSize() / 1024));
    LoadGameData();
    Psp_AudioStart();
    Port_Init();
    Game_FixConfig();
    Game_SetView(gPsp.view);
    Game_ViewTick();
#ifdef PMD_TEST
    uint32_t none = 0;
    Test_Input(&none);
#endif
    Psp_LogFlush();
    AgbMain();
    Backend_Fatal("The game ended unexpectedly.");
    return 0;
}
