/* settings.ini next to the EBOOT. The table below is also the in-game menu. */
#include "settings.h"
#include "psp_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PspSettings gPsp;

static const char *const kOnOff[] = { "0", "1", NULL };
static const char *const kOnOffLabel[] = { "Off", "On", NULL };
static const char *const kView[] = { "original", "psp", "wide", NULL };
static const char *const kViewLabel[] = { "Original", "PSP", "Wide", NULL };
static const char *const kScreen[] = { "stretched", "shape", "1:1", NULL };
static const char *const kScreenLabel[] = { "Full screen", "Original shape", "Original size", NULL };
static const char *const kPicture[] = { "sharp", "smooth", "raw", "xbrz", NULL };
static const char *const kPictureLabel[] = { "Sharp", "Smooth", "Raw pixels", "xBRZ", NULL };
static const char *const kMotionBlend[] = { "off", "light", "strong", NULL };
static const char *const kMotionBlendLabel[] = { "Off", "Light", "Strong", NULL };
static const char *const kOverlay[] = { "off", "scanlines", "grid", NULL };
static const char *const kOverlayLabel[] = { "Off", "Scanlines", "LCD grid", NULL };
static const char *const kFast[] = { "off", "square", "triangle", NULL };
static const char *const kFastLabel[] = { "Off", "Hold Square", "Hold Triangle", NULL };

#define NAMED(k, l, c, v, d, n) { k, l, c, &gPsp.v, d, 0, (int)(sizeof(n) / sizeof(n[0])) - 2, 1, n, n##Label }
#define NUMBER(k, l, c, v, d, lo, hi, st) { k, l, c, &gPsp.v, d, lo, hi, st, NULL, NULL }
const PspOption gPspOptions[] = {
    NAMED("view", "View", "how much of the world is shown: original (240x160), psp (320x176), wide (400x240)", view, VIEW_PSP, kView),
    NAMED("screen", "Screen size", "stretched, shape (right proportions), 1:1 (original size)", screen, SCREEN_STRETCHED, kScreen),
    NAMED("picture", "Filter", "sharp (exact), smooth, raw (nearest pixel), xbrz (smooth edges)", picture, PICTURE_XBRZ, kPicture),
    NAMED("motion_blend", "Motion blend", "off, light, strong: mixes in the previous picture, calmer when moving", motionBlend, 0, kMotionBlend),
    NAMED("overlay", "Overlay", "off, scanlines, grid", overlay, OVERLAY_LINES, kOverlay),
    NUMBER("overlay_strength", "Overlay strength", "Percent", overlayStrength, 30, 5, 80, 5),
    NAMED("color_correction", "Colour correction", "1 = use the three values below, 0 = the game's raw colours", colorCorrection, 1, kOnOff),
    NUMBER("saturation", "Saturation", "Percent of the recommended value, 0 to 200", saturation, 100, 0, 200, 5),
    NUMBER("contrast", "Contrast", "Percent of the recommended value, 50 to 150", contrast, 100, 50, 150, 5),
    NUMBER("brightness", "Brightness", "Percent of the recommended value, 50 to 150", brightness, 100, 50, 150, 5),
    NUMBER("volume", "Volume", "0 to 100", volume, 100, 0, 100, 5),
    NAMED("fast_forward", "Fast-forward", "Button to hold: off, square, triangle. The game then no longer gets it", fastForward, 0, kFast),
    NAMED("show_fps", "Show speed", "1 = show game speed and drawn pictures per second", showFps, 0, kOnOff),
    NAMED("log", NULL, "1 = write speed measurements to pmd.log", log, 0, kOnOff),
};
const int gPspOptionCount = sizeof(gPspOptions) / sizeof(gPspOptions[0]);

void Settings_Save(void)
{
    FILE *f = fopen("settings.ini", "wb");
    if (!f)
        return;
    fprintf(f, "# Pokemon Mystery Dungeon Red PSP\r\n");
    for (int i = 0; i < gPspOptionCount; ++i) {
        const PspOption *o = &gPspOptions[i];
        fprintf(f, "# %s\r\n", o->comment);
        if (o->names)
            fprintf(f, "%s=%s\r\n", o->key, o->names[*o->value]);
        else
            fprintf(f, "%s=%d\r\n", o->key, *o->value);
    }
    fclose(f);
}

void Settings_Load(void)
{
    char line[160], key[64], value[64];
    for (int i = 0; i < gPspOptionCount; ++i)
        *gPspOptions[i].value = gPspOptions[i].def;
    FILE *f = fopen("settings.ini", "rb");
    if (!f) {
        Settings_Save();
        return;
    }
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || sscanf(line, " %63[^= ] = %63s", key, value) != 2)
            continue;
        for (int i = 0; i < gPspOptionCount; ++i) {
            const PspOption *o = &gPspOptions[i];
            if (strcmp(key, o->key))
                continue;
            if (o->names) {
                for (int n = 0; o->names[n]; ++n)
                    if (!strcmp(value, o->names[n]))
                        *o->value = n;
            } else {
                const int v = atoi(value);
                *o->value = v < o->min ? o->min : v > o->max ? o->max : v;
            }
        }
    }
    fclose(f);
}

void Settings_Apply(void)
{
    /* 100 % in the menu: tuned by eye on a PSP-3000 */
    Ge_SetColors(gPsp.colorCorrection, gPsp.saturation * 0.0095f, gPsp.contrast * 0.0105f, gPsp.brightness * 0.0080f);
    gPspVolume = gPsp.volume * 0x8000 / 100;
}
