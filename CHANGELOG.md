# Changelog

## 0.03 - 2026-12-21
- First public version
- Changed: none of the ROM's data is in the program any more; it is read from the player's ROM at start
  (`romdata.bin` says where). The `.gba` file's name does not matter

## 0.02 - 2026-12-21
- Added: settings menu on the music-note button (or L + R + Select): view, screen size, xBRZ, sharp, smooth and raw
  filters, motion blend, scanlines or LCD grid, colour correction, volume, fast-forward, speed display
- Added: views *PSP* (320x176, default), *Wide* (400x240) and *Original* (240x160); GBA-sized menus and scenes fill the
  screen
- Changed: xBRZ only filters blocks that changed or came into view, in buffers that wrap around
- Changed: options of the 3DS port that do nothing on the PSP are left out of the game's menus
- Fixed: closing the menu with the music note opened it again when the button was let go

## 0.01 - 2026-12-20
- First PSP version: the game compiled for the PSP's processor, graphics-chip renderer, sound driver in C, input, saves
- Fixed: crash on the naming screen (buffers at odd addresses)
