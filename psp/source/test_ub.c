/* Test build UB=1: the game's code reports shifts by 32 or more and divisions by
 * zero, whose results differ between the GBA's processor and this one. */
#include <stdint.h>
#include <stdio.h>
void Backend_Log(const char *fmt, ...);
typedef struct { const char *file; uint32_t line, column; } Where;
static void Report(const char *what, Where *w, uint32_t a, uint32_t b)
{
    if (w->column == 0xFFFFFFFF)
        return; /* once per place */
    Backend_Log("[ub] %s %s:%u:%u (%d, %d)", what, w->file, (unsigned)w->line, (unsigned)w->column, (int)a, (int)b);
    w->column = 0xFFFFFFFF;
}
void __ubsan_handle_shift_out_of_bounds(void *d, uint32_t a, uint32_t b) { if (a != 0) Report("shift", d, a, b); }
void __ubsan_handle_divrem_overflow(void *d, uint32_t a, uint32_t b) { Report("division", d, a, b); }
