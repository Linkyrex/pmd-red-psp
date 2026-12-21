/* Draws the port's drawing list (port/core/gpulist.h) with the PSP's graphics chip.
 *
 * The background caches are 512x512 pictures of colour numbers and the sprite
 * texture holds colour numbers too: the chip reads them as they are, with the
 * game's palettes as its colour tables, so scrolling and fades cost nothing.
 * In all textures and tables bit 15 (the chip's alpha) set means clear.
 *
 * GBA blending: the target's alpha bit (the chip's stencil) keeps whether a
 * pixel can be blended onto. A blending rectangle is drawn twice: plain where
 * the bit is clear, blended where it is set.
 *
 * The list is drawn 1:1 into a picture of its own in video memory, which is
 * then filtered and scaled to the screen.
 *
 * Colour correction is one table of the 32768 colours: only palettes, the
 * list's few ready-made pixels and the border go through it. */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspge.h>
#include <pspgu.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "port/core/port.h"
#include "port/core/bgcache.h"
#include "port/core/gpulist.h"
#include "psp_port.h"
#include "settings.h"
#include "overlay.h"
#include "xbrz.h"

typedef struct { uint16_t u, v; int16_t x, y, z; } Vertex;
typedef struct { uint8_t tex, flags; uint16_t key; int first, count; } Batch;

/* Video memory: three screens, the last two pictures, their mix (5551), and a
 * picture scaled in width only (8888) */
#define SCREEN(i) ((i) * 0x44000)
#define VRAM_PICTURE(i) (0xCC000 + (i) * 0x3C000)
#define VRAM_MIX 0x144000
#define VRAM_WIDE 0x180000
#define TEXTURE(off) ((const void *)(0x04000000 + (off)))
#define VRAM_CPU(off) ((void *)(0x44000000 + (off)))

enum { SPRITE = GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D };

static unsigned int __attribute__((aligned(64))) sGuList[0x40000 / 4];
static Vertex __attribute__((aligned(64))) sVertices[GPU_MAX_QUADS * 2];
static Batch sBatches[GPU_MAX_QUADS];
static uint16_t __attribute__((aligned(64))) sClut[5][256]; /* shown: BG0-3, sprites */
static uint16_t sPalettes[5][256];                          /* ... before the colour correction */
static uint16_t __attribute__((aligned(64))) sPixels[GPU_STRIP_ROWS][GPU_STRIP_W]; /* corrected strips or software picture */
static int sScreen, sPicked;
static bool sXbrzReady;

/* What the last picture was made from, for drawing it again under the menu */
static struct {
    const GpuList *list;
    const uint16_t *frame;
    int stride, w, h;
    int scrollX, scrollY;
} sLast;

/* ---- Colours ------------------------------------------------------------- */

static uint16_t sColorTable[0x8000];
static const uint16_t *sColors; /* NULL: as they are */

void Ge_SetColors(int on, float saturation, float contrast, float brightness)
{
    static float light[32];
    static uint8_t level[1024];
    sColors = NULL;
    if (!on)
        return;
    for (int i = 0; i < 32; ++i) light[i] = powf((float)i / 31.0f, 2.2f);
    for (int i = 0; i < 1024; ++i) {
        float v = powf((float)i / 1023.0f, 1.0f / 2.2f);
        v = (v - 0.5f) * contrast + 0.5f;
        v = v <= 0.0f ? 0.0f : powf(v, 1.0f / brightness);
        v = v * 31.0f + 0.5f;
        level[i] = (uint8_t)(v > 31.0f ? 31 : (int)v);
    }
    for (unsigned c = 0; c < 0x8000; ++c) {
        const float in[3] = { light[c & 31], light[(c >> 5) & 31], light[c >> 10] };
        const float grey = 0.2126f * in[0] + 0.7152f * in[1] + 0.0722f * in[2];
        unsigned r = 0;
        for (int k = 0; k < 3; ++k) {
            float v = grey + (in[k] - grey) * saturation;
            v = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
            r |= (unsigned)level[(int)(v * 1023.0f)] << (k * 5);
        }
        sColorTable[c] = (uint16_t)r;
    }
    sColors = sColorTable;
}
static inline uint16_t Shown(uint16_t c) /* bit 15 (clear) stays */
{
    return sColors ? (c & 0x8000) | sColors[c & 0x7FFF] : c;
}
static void ShownPixels(uint16_t *out, const uint16_t *in, int n)
{
    if (sColors == NULL) {
        memcpy(out, in, n * 2);
        return;
    }
    uint16_t from = 0, to = Shown(0);
    for (int i = 0; i < n; i++) { /* mostly runs of one colour */
        if (in[i] != from) {
            from = in[i];
            to = Shown(from);
        }
        out[i] = to;
    }
}
static inline uint32_t Rgb(uint16_t c) /* BGR555 to the chip's 8888 */
{
    c = Shown(c);
    const uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return (r << 3 | r >> 2) | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2) << 16;
}

/* ---- Lists for the chip --------------------------------------------------- */

static void Begin(void)
{
    sceGuStart(GU_SEND, sGuList);
    sceGuSendCommandi(0x15, 0); /* drawing region: some targets are taller than the screen */
    sceGuSendCommandi(0x16, (511 << 10) | 511);
}
/* Recorded first, sent after the cache is written back: the chip would
 * otherwise read textures and vertices that are still in the CPU's cache. */
static void Send(void)
{
    sceGuFinish();
    sceKernelDcacheWritebackAll();
    sceGuSendList(GU_TAIL, sGuList, NULL);
    const uint64_t t = sceKernelGetSystemTimeWide();
    sceGuSync(0, 0);
    gPspPerf.ge += sceKernelGetSystemTimeWide() - t;
}
static void Target(int psm, int vram)
{
    sceGuDrawBufferList(psm, (void *)(uintptr_t)vram, 512);
}
/* sceGuScissor takes x, y, right, bottom */
static void Plain(void)
{
    sceGuDisable(GU_ALPHA_TEST);
    sceGuDisable(GU_STENCIL_TEST);
    sceGuDisable(GU_BLEND);
}

void Ge_Start(void)
{
    sceGuInit();
    sceGuStart(GU_DIRECT, sGuList);
    sceGuDrawBuffer(GU_PSM_5551, (void *)SCREEN(0), 512);
    sceGuDispBuffer(480, 272, (void *)SCREEN(0), 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_DITHER);
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuFinish();
    sceGuSync(0, 0);
    memset(VRAM_CPU(0), 0, 0x200000);
    sceDisplaySetMode(0, 480, 272);
    sceDisplaySetFrameBuf(VRAM_CPU(SCREEN(0)), 512, PSP_DISPLAY_PIXEL_FORMAT_5551, PSP_DISPLAY_SETBUF_IMMEDIATE);
    sXbrzReady = Xbrz_Init();
}
const uint16_t *Ge_Shown(void) { return VRAM_CPU(SCREEN(sScreen)); }

/* ---- Picture to screen ----------------------------------------------------- */

static void Blit(const void *tex, int stride, int sx, int sw, int sh, int dx, int dy, int dw, int dh, int filter)
{
    sceGuTexMode(GU_PSM_5551, 0, 0, GU_FALSE);
    sceGuTexImage(0, 512, 512, stride, tex);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    sceGuTexFilter(filter, filter);
    sceGuTexFlush();
    /* narrow columns keep the texture cache warm */
    enum { COLS = 8 };
    Vertex *v = sceGuGetMemory(COLS * 2 * sizeof(Vertex));
    for (int i = 0; i < COLS; ++i) {
        v[i * 2] = (Vertex){ sx + sw * i / COLS, 0, dx + dw * i / COLS, dy, 0 };
        v[i * 2 + 1] = (Vertex){ sx + sw * (i + 1) / COLS, sh, dx + dw * (i + 1) / COLS, dy + dh, 0 };
    }
    sceGuDrawArray(GU_SPRITES, SPRITE, COLS * 2, 0, v);
}

typedef struct { uint16_t u, v; uint32_t color; int16_t x, y, z, pad; } Strip;

/* Scales one direction exactly: every target row (or column) is the average of
 * the source area it covers, so a moving detail keeps its size and brightness.
 * Where two source rows meet, the second is blended over the first. */
static void ScaleExact(const void *tex, int psm, bool rows, int from, int to, int across, int acrossTo, int dx, int dy)
{
    Strip *v = sceGuGetMemory((to + from) * 2 * (int)sizeof(Strip));
    int n = 0, plain = 0;
    sceGuTexMode(psm, 0, 0, GU_FALSE);
    sceGuTexImage(0, 512, 256, 512, tex);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB); /* alpha comes from the vertices */
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexFlush();
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < to; ++i) {
            const int begin = i * from, end = begin + from; /* in 1/to source rows */
            int s = begin / to;
            uint32_t alpha = 255;
            if (pass == 1) {
                const int over = end - (s + 1) * to;
                if (over <= 0)
                    continue;
                ++s;
                alpha = (uint32_t)((over * 255 + from / 2) / from);
            }
            const uint32_t color = alpha << 24 | 0xffffff;
            if (rows) {
                v[n++] = (Strip){ 0, s, color, dx, dy + i, 0, 0 };
                v[n++] = (Strip){ across, s + 1, color, dx + acrossTo, dy + i + 1, 0, 0 };
            } else {
                v[n++] = (Strip){ s, 0, color, dx + i, dy, 0, 0 };
                v[n++] = (Strip){ s + 1, across, color, dx + i + 1, dy + acrossTo, 0, 0 };
            }
        }
        if (pass == 0)
            plain = n;
    }
    const int type = GU_TEXTURE_16BIT | GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D;
    sceGuDisable(GU_BLEND);
    sceGuDrawArray(GU_SPRITES, type, plain, 0, v);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuDrawArray(GU_SPRITES, type, n - plain, 0, v + plain);
    sceGuDisable(GU_BLEND);
}

/* The chip hands the picture to main memory, the CPU filters it there. Both
 * keep it in buffers that wrap around (xbrz.h). */
static const uint16_t *XbrzPicture(int vram, int w, int h)
{
    uint16_t *in = Xbrz_Input();
    const int x = sLast.scrollX & (XBRZ_IN_STRIDE - 1), y = sLast.scrollY & (XBRZ_IN_ROWS - 1);
    const int wl = x + w > XBRZ_IN_STRIDE ? XBRZ_IN_STRIDE - x : w, ht = y + h > XBRZ_IN_ROWS ? XBRZ_IN_ROWS - y : h;
    for (int i = 0; i < 4; i++) {
        const int right = i & 1, low = i >> 1, cw = right ? w - wl : wl, ch = low ? h - ht : ht;
        if (cw > 0 && ch > 0)
            sceGuCopyImage(GU_PSM_5551, right ? wl : 0, low ? ht : 0, cw, ch, 512, (void *)TEXTURE(vram),
                           right ? 0 : x, low ? 0 : y, XBRZ_IN_STRIDE, in);
    }
    sceGuTexSync();
    Send();
    sceKernelDcacheInvalidateRange(in, XBRZ_IN_STRIDE * XBRZ_IN_ROWS * 2);
    /* the time that is left of this frame, the final drawing taken off */
    const int left = 13000 - (int)(sceKernelGetSystemTimeWide() - gPspFrameStart);
    const uint16_t *out = Xbrz_Run(w, h, x, y, left < 1500 ? 1500 : left > 7000 ? 7000 : left);
    Begin();
    return out;
}

/* Its result to the screen: narrow columns, cut where the buffer wraps around (the chip wraps the rows) */
static void BlitXbrz(const uint16_t *pixels, int w, int h, int dx, int dy, int dw, int dh)
{
    typedef struct { float u, v, x, y, z; } Exact;
    const int x = (sLast.scrollX & (XBRZ_IN_STRIDE - 1)) * 2, y = (sLast.scrollY & (XBRZ_IN_ROWS - 1)) * 2;
    const float scale = (float)(w * 2) / dw;
    sceGuTexMode(GU_PSM_5551, 0, 0, GU_FALSE);
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGB);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_REPEAT);
    const int wrap = (int)((XBRZ_OUT_STRIDE - x) / scale + 0.999f); /* the first column behind the wrap */
    for (int a = 0, b; a < dw; a = b) {
        b = a + 60 > dw ? dw : a + 60;
        if (a < wrap && b > wrap)
            b = wrap;
        const float from = a >= wrap ? x + a * scale - XBRZ_OUT_STRIDE : x + a * scale;
        const int base = from < 8 ? 0 : ((int)from - 1) & ~7;
        sceGuTexImage(0, 512, 512, XBRZ_OUT_STRIDE, pixels + base);
        sceGuTexFlush();
        Exact *v = sceGuGetMemory(2 * sizeof(Exact));
        v[0] = (Exact){ from - base, y, dx + a, dy, 0 };
        v[1] = (Exact){ from - base + (b - a) * scale, y + h * 2, dx + b, dy + dh, 0 };
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, NULL, v);
    }
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
}

/* The picture in sPicked: mixed, filtered, scaled, with everything over it. Its list is open and gets closed. */
static void Output(int w, int h, uint32_t border)
{
    int picture = VRAM_PICTURE(sPicked);
    Plain();
    if (gPsp.motionBlend) { /* a share of the previous picture, like the GBA's slow screen */
        const unsigned share = gPsp.motionBlend == 1 ? 0x40 : 0x70;
        Target(GU_PSM_5551, VRAM_MIX);
        sceGuScissor(0, 0, w, h);
        Blit(TEXTURE(picture), 512, 0, w, h, 0, 0, w, h, GU_NEAREST);
        sceGuEnable(GU_BLEND);
        sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, share * 0x010101u, (0xff - share) * 0x010101u);
        Blit(TEXTURE(VRAM_PICTURE(sPicked ^ 1)), 512, 0, w, h, 0, 0, w, h, GU_NEAREST);
        sceGuDisable(GU_BLEND);
        picture = VRAM_MIX;
    }
    int dw = 480, dh = 272;
    if (gPsp.screen == SCREEN_SHAPE) {
        if (w * 272 > h * 480) dh = h * 480 / w;
        else dw = w * 272 / h;
    } else if (gPsp.screen == SCREEN_1_1) {
        dw = w;
        dh = h;
    }
    const int x = (480 - dw) / 2, y = (272 - dh) / 2;
    const bool same = dw == w && dh == h;
    const bool sharp = gPsp.picture == PICTURE_SHARP && !same;
    const bool wide = sharp && dw % w; /* not a whole multiple: width needs the same care */
    if (wide) {
        Target(GU_PSM_8888, VRAM_WIDE);
        sceGuScissor(0, 0, dw, h);
        ScaleExact(TEXTURE(picture), GU_PSM_5551, false, w, dw, h, h, 0, 0);
    }
    const uint16_t *filtered = NULL;
    if (gPsp.picture == PICTURE_XBRZ && !same && sXbrzReady)
        filtered = XbrzPicture(picture, w, h);
    sScreen = (sScreen + 1) % 3;
    Target(GU_PSM_5551, SCREEN(sScreen));
    sceGuScissor(0, 0, 480, 272);
    if (dw != 480 || dh != 272) {
        sceGuClearColor(border);
        sceGuClear(GU_COLOR_BUFFER_BIT);
    }
    if (filtered) {
        BlitXbrz(filtered, w, h, x, y, dw, dh);
    } else if (sharp)
        ScaleExact(TEXTURE(wide ? VRAM_WIDE : picture), wide ? GU_PSM_8888 : GU_PSM_5551, true, h, dh, wide ? dw : w, dw, x, y);
    else
        Blit(TEXTURE(picture), 512, 0, w, h, x, y, dw, dh, gPsp.picture == PICTURE_SMOOTH && !same ? GU_LINEAR : GU_NEAREST);
    Overlay_Lines(x, y, x + dw, y + dh);
    Overlay_Speed();
    Menu_Draw();
    Send();
    sceDisplaySetFrameBuf(VRAM_CPU(SCREEN(sScreen)), 512, PSP_DISPLAY_PIXEL_FORMAT_5551, PSP_DISPLAY_SETBUF_NEXTFRAME);
}

static void DrawSoftware(void)
{
    for (int y = 0; y < sLast.h; y++)
        ShownPixels(sPixels[y], sLast.frame + y * sLast.stride, sLast.w);
    Begin();
    Plain();
    Target(GU_PSM_5551, VRAM_PICTURE(sPicked));
    sceGuScissor(0, 0, sLast.w, sLast.h);
    Blit(sPixels, 512, 0, sLast.w, sLast.h, 0, 0, sLast.w, sLast.h, GU_NEAREST);
    Output(sLast.w, sLast.h, 0xFF000000);
}

void Ge_Software(const uint16_t *frame, int stride, int w, int h)
{
    sLast.list = NULL;
    sLast.frame = frame;
    sLast.stride = stride;
    sLast.w = w;
    sLast.h = h;
    sPicked ^= 1;
    DrawSoftware();
}

/* ---- Drawing list to picture ----------------------------------------------- */

/* The rectangles back to front, cut to the picture, joined where texture and drawing are the same */
#ifdef PMD_TEST
unsigned gTestLayers = 0x1F; /* bits 0-3 backgrounds, 4 sprites */
#endif
static int MakeBatches(const GpuList *l)
{
    static uint16_t order[GPU_MAX_QUADS], start[1025];
    int batches = 0, used = 0;
    memset(start, 0, sizeof(start));
    for (int i = 0; i < l->quadCount; i++)
        start[1024 - (l->quads[i].key & 1023)]++;
    for (int k = 1; k <= 1024; k++)
        start[k] += start[k - 1];
    for (int i = 0; i < l->quadCount; i++)
        order[start[1023 - (l->quads[i].key & 1023)]++] = i;

    for (int n = 0; n < l->quadCount; n++) {
        const GpuQuad *q = &l->quads[order[n]];
#ifdef PMD_TEST
        if (!(gTestLayers & (q->tex == GTEX_OBJ ? 16 : q->tex == GTEX_STRIP ? 1 << (q->key & 3) : 1 << q->tex)))
            continue;
#endif
        int x0 = q->dx, y0 = q->dy, x1 = x0 + q->w, y1 = y0 + q->h;
        int u0 = q->sx, v0 = q->sy, u1 = u0 + q->w, v1 = v0 + q->h, du = 1, dv = 1;
        if (q->flags & GQ_HFLIP) { int t = u0; u0 = u1; u1 = t; du = -1; }
        if (q->flags & GQ_VFLIP) { int t = v0; v0 = v1; v1 = t; dv = -1; }
        if (x0 < 0) { u0 -= x0 * du; x0 = 0; }
        if (y0 < 0) { v0 -= y0 * dv; y0 = 0; }
        if (x1 > l->w) { u1 -= (x1 - l->w) * du; x1 = l->w; }
        if (y1 > l->h) { v1 -= (y1 - l->h) * dv; y1 = l->h; }
        if (x0 >= x1 || y0 >= y1)
            continue;
        const uint8_t flags = q->flags & (GQ_BLEND | GQ_SECOND);
        Batch *b = &sBatches[batches - 1];
        if (batches == 0 || b->tex != q->tex || b->flags != flags || ((flags & GQ_BLEND) && b->key != q->key)) {
            b = &sBatches[batches++];
            *b = (Batch){ q->tex, flags, q->key, used, 0 };
        }
        sVertices[used++] = (Vertex){ u0, v0, x0, y0, 0 };
        sVertices[used++] = (Vertex){ u1, v1, x1, y1, 0 };
        b->count += 2;
    }
    return batches;
}

static void SetTexture(int tex)
{
    if (tex == GTEX_STRIP) {
        sceGuTexMode(GU_PSM_5551, 0, 0, 0);
        sceGuTexImage(0, 512, 512, 512, sPixels);
    }
    else if (tex == GTEX_OBJ) {
        sceGuClutMode(GU_PSM_5551, 0, 0xFF, 0);
        sceGuClutLoad(256 / 8, sClut[4]);
        sceGuTexMode(GU_PSM_T16, 0, 0, 0);
        sceGuTexImage(0, 512, 512, 512, gGpuObj);
    }
    else if (gBgCache[tex].indexOk) {
        sceGuClutMode(GU_PSM_5551, 0, 0xFF, 0);
        sceGuClutLoad(256 / 8, sClut[tex]);
        sceGuTexMode(GU_PSM_T8, 0, 0, 0);
        sceGuTexImage(0, 512, 512, 512, gBgCache[tex].idx);
    }
    else {
        sceGuTexMode(GU_PSM_5551, 0, 0, 0);
        sceGuTexImage(0, 512, 512, 512, gBgCache[tex].px);
    }
}

static void DrawList(void)
{
    const GpuList *l = sLast.list;
    const int batches = MakeBatches(l);
    for (int i = 0; i < 5; i++)
        for (int k = 0; k < 256; k++)
            sClut[i][k] = Shown(sPalettes[i][k]);
    for (int y = 0; y < l->stripRows; y++)
        ShownPixels(sPixels[y], gGpuStrip[y], l->w);

    Begin();
    Target(GU_PSM_5551, VRAM_PICTURE(sPicked));
    sceGuScissor(0, 0, l->w, l->h);
    Plain();
    sceGuClearColor(Rgb(l->backdrop));
#ifdef PMD_TEST
    if (gTestLayers != 0x1F)
        sceGuClearColor(0xFFFF00FF);
#endif
    sceGuClearStencil(l->bdSecond ? 0xFF : 0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_STENCIL_BUFFER_BIT);
    sceGuTexFlush();
    sceGuTexFunc(GU_TFX_REPLACE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuEnable(GU_ALPHA_TEST);
    sceGuAlphaFunc(GU_EQUAL, 0, 0xFF);
    sceGuEnable(GU_STENCIL_TEST);
    const uint32_t eva = (l->eva >= 16 ? 255 : l->eva * 16) * 0x010101u, evb = (l->evb >= 16 ? 255 : l->evb * 16) * 0x010101u;
    sceGuBlendFunc(GU_ADD, GU_FIX, GU_FIX, eva, evb);
    int tex = -1;
    for (int i = 0; i < batches; i++) {
        const Batch *b = &sBatches[i];
        if (b->tex != tex)
            SetTexture(tex = b->tex);
        if (b->flags & GQ_BLEND) {
            sceGuStencilFunc(GU_EQUAL, 0, 0x80);
            sceGuStencilOp(GU_KEEP, GU_KEEP, GU_KEEP);
            sceGuDrawArray(GU_SPRITES, SPRITE, b->count, NULL, &sVertices[b->first]);
            sceGuStencilFunc(GU_EQUAL, 0x80, 0x80);
            sceGuStencilOp(GU_KEEP, GU_KEEP, GU_ZERO);
            sceGuEnable(GU_BLEND);
            sceGuDrawArray(GU_SPRITES, SPRITE, b->count, NULL, &sVertices[b->first]);
            sceGuDisable(GU_BLEND);
        }
        else {
            sceGuStencilFunc(GU_ALWAYS, (b->flags & GQ_SECOND) ? 0xFF : 0, 0xFF);
            sceGuStencilOp(GU_KEEP, GU_KEEP, GU_REPLACE);
            sceGuDrawArray(GU_SPRITES, SPRITE, b->count, NULL, &sVertices[b->first]);
        }
    }
    Output(l->w, l->h, 0xFF000000 | Rgb(l->border & 0x7FFF));
}

void Ge_List(const void *list)
{
    const GpuList *l = list;
    sLast.list = l;
    for (int i = 0; i < 4; i++)
        memcpy(sPalettes[i], gBgCache[i].table, 512);
    for (int i = 0; i < 256; i++)
        sPalettes[4][i] = ((const uint16_t *)gPortPltt)[256 + i] & 0x7FFF;
    sPalettes[4][0] = 0x8000;
    /* how far the world has scrolled: the rearmost background's first rectangle */
    int rear = -1;
    for (int i = 0; i < l->quadCount; i++) {
        const GpuQuad *q = &l->quads[i];
        if (q->tex <= GTEX_BG3 && q->tex > rear) {
            rear = q->tex;
            sLast.scrollX = q->sx - q->dx;
            sLast.scrollY = q->sy - q->dy;
        }
    }
    sPicked ^= 1;
    DrawList();
}

void Ge_Redraw(void)
{
    if (sLast.list != NULL)
        DrawList();
    else if (sLast.frame != NULL)
        DrawSoftware();
}

#ifdef PMD_TEST
void Test_Picture(unsigned tick) /* the picture as the game has it: width, height, pixels */
{
    char n[32];
    sprintf(n, "pic%05u.raw", tick);
    const int w = sLast.list ? sLast.list->w : sLast.w, h = sLast.list ? sLast.list->h : sLast.h;
    const uint16_t head[2] = { w, h };
    SceUID f = sceIoOpen(n, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    sceIoWrite(f, head, 4);
    for (int y = 0; y < h; y++)
        sceIoWrite(f, (const uint16_t *)VRAM_CPU(VRAM_PICTURE(sPicked)) + y * 512, w * 2);
    sceIoClose(f);
}
/* Compares the chip's picture with the software renderer's */
extern uint16_t *gPortListCheck;
extern uint8_t gPortTitleView;
void Test_CompareStart(void)
{
    static uint16_t soft[SCREEN_W_MAX * SCREEN_H_MAX];
    gPortListCheck = soft;
}
void Test_Compare(const void *list, unsigned tick)
{
    const GpuList *l = list;
    static uint16_t chip[512];
    const uint16_t *soft = gPortListCheck;
    static unsigned frames, wrong, shots, small;
    if (gPortTitleView || l->quadCount == 0 || l->border) /* the list differs on purpose there */
        return;
    unsigned bad = 0, slight = 0;
    int fx = 0, fy = 0;
    for (int y = 0; y < l->h; y++) {
        memcpy(chip, ((const uint16_t *)VRAM_CPU(VRAM_PICTURE(sPicked))) + y * 512, l->w * 2);
        for (int x = 0; x < l->w; x++) {
            const uint16_t a = chip[x] & 0x7FFF, b = soft[y * l->w + x] & 0x7FFF;
            if (a == b)
                continue;
            int d = 0;
            for (int s = 0; s < 15; s += 5) {
                const int e = (a >> s & 31) - (b >> s & 31);
                if (e > d) d = e;
                if (-e > d) d = -e;
            }
            if (d <= 1) { slight++; continue; }
            if (!bad++) { fx = x; fy = y; }
        }
    }
    frames++;
    small += slight != 0;
    if (bad) {
        wrong++;
        if (shots < 8 && wrong % 10 == 1) {
            char n[32];
            sprintf(n, "cmp%05u.raw", tick);
            SceUID f = sceIoOpen(n, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
            const uint16_t head[2] = { l->w, l->h };
            sceIoWrite(f, head, 4);
            for (int y = 0; y < l->h; y++) {
                memcpy(chip, ((const uint16_t *)VRAM_CPU(VRAM_PICTURE(sPicked))) + y * 512, l->w * 2);
                sceIoWrite(f, chip, l->w * 2);
            }
            sceIoWrite(f, soft, l->w * l->h * 2);
            sceIoClose(f);
            shots++;
        }
        if (wrong <= 40)
            Backend_Log("[cmp] frame %u: %u pixels wrong, first %d,%d chip %04x software %04x; %d quads", tick, bad, fx, fy,
                        ((const uint16_t *)VRAM_CPU(VRAM_PICTURE(sPicked)))[fy * 512 + fx], soft[fy * l->w + fx], l->quadCount);
    }
    if (frames % 600 == 0)
        Backend_Log("[cmp] %u frames compared, %u wrong, %u with rounding differences", frames, wrong, small);
}
#endif
