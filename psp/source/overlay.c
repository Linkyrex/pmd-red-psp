/* Text, the settings menu and the speed display, drawn over the finished picture. */
#include "overlay.h"
#include "settings.h"
#include "psp_port.h"
#include <pspctrl.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>

extern unsigned char msx[]; /* 8x8 font of the PSP SDK */
static uint16_t sFont[128 * 128] __attribute__((aligned(64)));
static bool sFontReady;
typedef struct { uint16_t u, v; uint32_t color; int16_t x, y, z, pad; } Glyph;
typedef struct { uint32_t color; int16_t x, y, z, pad; } Corner;

static void Begin(void) {
    if (!sFontReady) {
        for (int c = 0; c < 256; ++c)
            for (int y = 0; y < 8; ++y)
                for (int x = 0; x < 8; ++x)
                    sFont[((c >> 4) * 8 + y) * 128 + (c & 15) * 8 + x] = (msx[c * 8 + y] & (0x80 >> x)) ? 0xffff : 0;
        sceKernelDcacheWritebackRange(sFont, sizeof(sFont));
        sFontReady = true;
    }
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
}
static void End(void) {
    sceGuDisable(GU_ALPHA_TEST);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_TEXTURE_2D);
}
static void Box(int x0, int y0, int x1, int y1, uint32_t color) {
    Corner* v = sceGuGetMemory(2 * sizeof(Corner));
    v[0] = (Corner){ color, (int16_t)x0, (int16_t)y0, 0, 0 };
    v[1] = (Corner){ color, (int16_t)x1, (int16_t)y1, 0, 0 };
    sceGuDisable(GU_TEXTURE_2D);
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
}
/* 8 wide, 16 high */
static void Text(int x, int y, uint32_t color, const char* s) {
    const int n = (int)strlen(s);
    if (n == 0)
        return;
    sceGuEnable(GU_TEXTURE_2D);
    sceGuEnable(GU_ALPHA_TEST);
    sceGuAlphaFunc(GU_GREATER, 0, 0xff);
    sceGuTexMode(GU_PSM_5551, 0, 0, GU_FALSE);
    sceGuTexImage(0, 128, 128, 128, sFont);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexFlush();
    for (int shadow = 1; shadow >= 0; --shadow) {
        Glyph* v = sceGuGetMemory(n * 2 * (int)sizeof(Glyph));
        for (int i = 0; i < n; ++i) {
            const int c = (unsigned char)s[i], u = (c & 15) * 8, w = (c >> 4) * 8, px = x + i * 8 + shadow, py = y + shadow;
            const uint32_t col = shadow ? 0xff000000u : color;
            v[i * 2] = (Glyph){ (uint16_t)u, (uint16_t)w, col, (int16_t)px, (int16_t)py, 0, 0 };
            v[i * 2 + 1] = (Glyph){ (uint16_t)(u + 8), (uint16_t)(w + 8), col, (int16_t)(px + 8), (int16_t)(py + 16), 0, 0 };
        }
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, n * 2, 0, v);
    }
}

/* Dark lines on every 2nd PSP row (and column): even, whatever the scaling. */
void Overlay_Lines(int x0, int y0, int x1, int y1) {
    if (gPsp.overlay == OVERLAY_OFF)
        return;
    const uint32_t color = (uint32_t)(gPsp.overlayStrength * 255 / 100) << 24;
    const int rows = (y1 - y0) / 2, cols = gPsp.overlay == OVERLAY_GRID ? (x1 - x0) / 2 : 0;
    Begin();
    sceGuDisable(GU_TEXTURE_2D);
    Corner* v = sceGuGetMemory((rows + cols) * 2 * (int)sizeof(Corner));
    for (int i = 0; i < rows; ++i) {
        v[i * 2] = (Corner){ color, (int16_t)x0, (int16_t)(y0 + i * 2 + 1), 0, 0 };
        v[i * 2 + 1] = (Corner){ color, (int16_t)x1, (int16_t)(y0 + i * 2 + 2), 0, 0 };
    }
    for (int i = 0; i < cols; ++i) {
        v[(rows + i) * 2] = (Corner){ color, (int16_t)(x0 + i * 2 + 1), (int16_t)y0, 0, 0 };
        v[(rows + i) * 2 + 1] = (Corner){ color, (int16_t)(x0 + i * 2 + 2), (int16_t)y1, 0, 0 };
    }
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D, (rows + cols) * 2, 0, v);
    End();
}

static bool sOpen, sChanged;

void Overlay_Speed(void) {
    static unsigned lastTime, ticks, drawn;
    static char text[32];
    ++drawn;
    const unsigned now = sceKernelGetSystemTimeLow();
    if (now - lastTime >= 500000u) {
        const unsigned total = gPspTicks, span = now - lastTime;
        snprintf(text, sizeof(text), "%u%%  %u fps", (unsigned)((total - ticks) * 100ull * 1000000ull / span * 1000 / 59940),
                 (unsigned)((drawn * 1000000ull + span / 2) / span));
        ticks = total;
        drawn = 0;
        lastTime = now;
    }
    if (!gPsp.showFps || sOpen)
        return;
    Begin();
    Text(6, 252, 0xffffffffu, text);
    End();
}

static int sRow, sRepeat;
static unsigned sLast;

static int Rows(void) { /* options shown in the menu + reset + close */
    int n = 0;
    while (n < gPspOptionCount && gPspOptions[n].label)
        ++n;
    return n + 2;
}
bool Menu_IsOpen(void) { return sOpen; }
void Menu_Open(void) {
    sOpen = true;
    sChanged = false;
    sLast = ~0u;
}
void Menu_Input(unsigned buttons) {
    const unsigned pressed = buttons & ~sLast;
    const int rows = Rows();
    unsigned move = pressed;
    if (buttons & (PSP_CTRL_UP | PSP_CTRL_DOWN | PSP_CTRL_LEFT | PSP_CTRL_RIGHT)) {
        if (++sRepeat > 20 && sRepeat % 4 == 0)
            move = buttons;
    } else {
        sRepeat = 0;
    }
    sLast = buttons;
    if (move & PSP_CTRL_UP) sRow = (sRow + rows - 1) % rows;
    if (move & PSP_CTRL_DOWN) sRow = (sRow + 1) % rows;
    int dir = (move & PSP_CTRL_RIGHT) ? 1 : (move & PSP_CTRL_LEFT) ? -1 : 0;
    const bool ok = pressed & PSP_CTRL_CROSS;
    if (sRow < rows - 2) {
        const PspOption* o = &gPspOptions[sRow];
        int v = *o->value;
        if (o->names) {
            if (ok) dir = 1;
            v = (v + dir + o->max + 1) % (o->max + 1);
        } else if (pressed & PSP_CTRL_SQUARE) {
            v = o->def;
        } else {
            v += dir * o->step;
            v = v < o->min ? o->min : v > o->max ? o->max : v;
        }
        if (v != *o->value) {
            *o->value = v;
            sChanged = true;
            Settings_Apply();
        }
    } else if (ok && sRow == rows - 2) {
        for (int i = 0; i < rows - 2; ++i)
            *gPspOptions[i].value = gPspOptions[i].def;
        sChanged = true;
        Settings_Apply();
    } else if (ok) {
        sOpen = false;
    }
    if (pressed & (PSP_CTRL_CIRCLE | PSP_CTRL_NOTE | PSP_CTRL_START))
        sOpen = false;
    if (!sOpen && sChanged)
        Settings_Save();
}
void Menu_Draw(void) {
    if (!sOpen)
        return;
    enum { X = 12, Y = 6, W = 250, H = 16 };
    const int rows = Rows();
    Begin();
    Box(X - 4, Y - 4, X + W, Y + 24 + rows * H, 0xe0281808u);
    Box(X - 4, Y - 4, X + W, Y + 16, 0xd0406020u);
    Text(X + 2, Y - 2, 0xff90f0ffu, "Settings");
    for (int i = 0; i < rows; ++i) {
        const int y = Y + 20 + i * H;
        const bool on = i == sRow;
        char value[24] = "";
        const char* label = i == rows - 2 ? "Reset all" : i == rows - 1 ? "Back to the game" : gPspOptions[i].label;
        if (i < rows - 2) {
            const PspOption* o = &gPspOptions[i];
            if (o->labels) snprintf(value, sizeof(value), "%s", o->labels[*o->value]);
            else snprintf(value, sizeof(value), "%d", *o->value);
        }
        if (on)
            Box(X - 4, y, X + W, y + H, 0x80a0c040u);
        Text(X + 2, y, on ? 0xffffffffu : 0xffd0d0d0u, label);
        Text(X + W - 10 - (int)strlen(value) * 8, y, on ? 0xff90f0ffu : 0xffd0d0d0u, value);
    }
    End();
}
