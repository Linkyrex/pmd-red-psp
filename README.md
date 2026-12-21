# Pokémon Mystery Dungeon: Red Rescue Team for PSP

*Pokémon Mystery Dungeon: Red Rescue Team*, running natively on the Sony PSP. Not an emulator: the decompiled game is
compiled for the PSP's own processor, and its graphics chip draws the picture.

| | |
|---|---|
| ![Title screen](docs/images/title.png) | ![The story](docs/images/town.png) |
| ![Tiny Woods](docs/images/dungeon.png) | ![Settings menu](docs/images/menu.png) |

- **Full screen**, with a wider view of the world than the GBA: *PSP* (320x176, default), *Wide* (400x240) or
  *Original* (240x160)
- **60 pictures per second**, measured on a PSP-3000; at busy moments some pictures are skipped, the game keeps its speed
- **xBRZ filter** for smooth edges, or sharp, smooth and raw pixels
- **Settings menu** on the music-note button: view, screen size, filters, scanlines, colours, volume, fast-forward
- **Your saves**: standard 128 KB GBA saves, three slots; they work in emulators too
- **Run options** of the 3DS port it is based on, picked when you start a new game

> [!IMPORTANT]
> **You need your own copy of the game.** No ROM is included and none will be provided. Please do not ask for one.

> [!NOTE]
> This is an early version. The story up to the first dungeon, the dungeon and saving ran on a real PSP-3000, and
> automated tests play the start, menus, saving and loading, but nobody has played it from start to end yet. Keep backups of your save and
> [report](../../issues) what you find.

## Install

You need a **PSP-2000, 3000 or Go** with custom firmware. The PSP-1000 does not have enough memory.

1. Download the zip from [Releases](../../releases) and copy the folder `PMD_RED` to `PSP/GAME/` on the memory card.
2. Put your `.gba` file into that folder. Its name does not matter.
3. Optional: put an emulator save there, named `pmd-red-1.sav` (128 KB).
4. Start it from *Game → Memory Stick*. The first seconds read the game's data from your ROM.

| Version | Code | SHA-1 |
|---|---|---|
| USA | B24E | `9f4cfc5b5f4859d17169a485462e977c7aac2b89` |

Other versions (Europe), hacks and trimmed ROMs do not work: the port says so and stops.

## Controls

| PSP | Game |
|---|---|
| D-pad, analog stick | move |
| Cross / Circle | A / B |
| L / R / Start / Select | the same |
| Triangle | A in menus, the menu where you walk |
| Square | Select in item lists that it sorts |
| ♪ (music note), or L + R + Select | settings menu |
| HOME | quit |

## Settings

The game pauses while the menu is open, and the picture behind it shows every change at once.

| Setting | Choices |
|---|---|
| View | PSP, Wide, Original; a new view is taken over the next time you walk freely |
| Screen size | full screen, right proportions, original size |
| Filter | xBRZ, sharp, smooth, raw pixels |
| Motion blend | mixes in the previous picture |
| Overlay | scanlines or LCD grid, with adjustable strength |
| Colour correction | on or off; saturation, contrast and brightness apply when it is on |
| Volume, fast-forward, speed display | |

Cross changes a setting, Square resets a number, Circle closes the menu. Everything is kept in `settings.ini`; `log=1` there writes speed
measurements to `pmd.log`.

Saves are `pmd-red-1.sav` to `pmd-red-3.sav` (Game Options > Change Current Save Data on the title menu), the port's
own options `config.ini`.

## Something wrong?

- **"No ROM found":** the `.gba` must be in `PSP/GAME/PMD_RED/`, next to `EBOOT.PBP`, and be the USA version.
- **The music note does nothing:** `buttons.prx` must be next to `EBOOT.PBP`. L + R + Select always works.
- **Not full speed:** choose another filter or the *Original* view; xBRZ needs the most time, *Raw pixels* the least.
- **Anything else:** set `log=1` in `settings.ini`, make it happen again, and attach `pmd.log` (after a restart:
  `pmd_old.log`) to an [issue](../../issues) with your PSP model and firmware.

## Build it yourself

```sh
./build.sh      # -> build/pbp/EBOOT.PBP, buttons.prx, game.dat, romdata.bin
```

Uses the [PSP toolchain](https://pspdev.github.io) and `arm-none-eabi-gcc` if installed, else Docker. No ROM is needed
to build: [docs/BUILDING.md](docs/BUILDING.md).

[Building](docs/BUILDING.md) · [How it works](docs/HOW_IT_WORKS.md) · [Testing](docs/TESTING.md) ·
[Contributing](CONTRIBUTING.md) · [Changes](CHANGELOG.md)

## Credits and license

This port stands on [pret/pmd-red](https://github.com/pret/pmd-red) (the decompilation) and
[pmd-red-3ds](https://github.com/nibbles517/pmd-red-3ds) by nibbles517 (the native 3DS port it is based on).
Everyone and everything else: [CREDITS.md](CREDITS.md).

The port's own code is licensed under the GPL-3.0-or-later, see [LICENSE](LICENSE); components keep their own licenses.

An unofficial fan project, not affiliated with or endorsed by Nintendo, Creatures Inc., GAME FREAK inc., Spike Chunsoft
or Sony. Pokémon Mystery Dungeon is © Nintendo, Creatures Inc., GAME FREAK inc. and Spike Chunsoft.
