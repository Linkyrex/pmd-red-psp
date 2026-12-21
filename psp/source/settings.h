#pragma once
#include <stdbool.h>
enum { VIEW_ORIGINAL, VIEW_PSP, VIEW_WIDE };
enum { SCREEN_STRETCHED, SCREEN_SHAPE, SCREEN_1_1 };
enum { PICTURE_SHARP, PICTURE_SMOOTH, PICTURE_RAW, PICTURE_XBRZ };
enum { OVERLAY_OFF, OVERLAY_LINES, OVERLAY_GRID };

typedef struct PspSettings {
    int view, screen, picture, motionBlend, overlay, overlayStrength;
    int colorCorrection, saturation, contrast, brightness;
    int volume, showFps, fastForward, log;
} PspSettings;
extern PspSettings gPsp;

typedef struct PspOption {
    const char *key;         /* settings.ini */
    const char *label;       /* menu; NULL = settings.ini only */
    const char *comment;     /* settings.ini */
    int *value;
    int def, min, max, step;
    const char *const *names; /* NULL = number */
    const char *const *labels;
} PspOption;
extern const PspOption gPspOptions[];
extern const int gPspOptionCount;

void Settings_Load(void);
void Settings_Save(void);
void Settings_Apply(void); /* after changing a value: colours, volume, view */
