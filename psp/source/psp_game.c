/* What the PSP side needs from the game. Compiled like game code. */
#include "global.h"
#include "structs/str_dungeon.h"
#include "port_game.h"
#include "run_dungeon.h"
#include "dungeon_map_access.h"
#include "dungeon_tilemap.h"

void Port_UpdateScreenSize(void);
extern bool8 gPortGroundRunning;

static s32 sWanted = -1;

void Game_FixConfig(void)
{
    gPortConfig.frameSkip = PORT_FRAMESKIP_AUTO;
    gPortConfig.dualCore = 0;
    gPortConfig.gpuDrawOff = 0;
    gPortConfig.mainScreenTop = 1;
    gPortConfig.subScreenDisabled = 1;
    gPortConfig.musicStyle = gPortConfig.sfxStyle = PORT_MUSIC_GBA;
    gPortConfig.extraMusic = 0;
}

void Game_SetView(int view)
{
    static const u8 sizes[] = { PORT_SIZE_GBA, PORT_SIZE_DS, PORT_SIZE_3DS };
    sWanted = sizes[view];
}

/* Windows and the floor are laid out for a view: it only changes while the
 * player walks freely, or in no scene at all (the title). */
bool8 Game_ViewTick(void)
{
    if (sWanted < 0)
        return FALSE;
    if (gPortConfig.layout[0][0] == sWanted) {
        sWanted = -1;
        return FALSE;
    }
    if ((gDungeon != NULL || gPortGroundRunning) && gPortFieldControl == 0)
        return FALSE;
    gPortConfig.layout[0][0] = sWanted;
    sWanted = -1;
    Port_UpdateScreenSize();
    if (gDungeon != NULL) {
        UpdateCamera(0);
        UpdateTrapsVisibility();
    }
    return TRUE;
}
