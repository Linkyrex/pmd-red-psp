# How the port works

| Folder | Content |
|---|---|
| `build/upstream` | pret's decompilation with `patches/pmd-red.patch` (fetched, not in this repository) |
| `port/core` | platform core of the 3DS port: frame, renderer, drawing list, saves, sound glue, ROM data |
| `port/decomp` | headers the game's code sees from the port |
| `psp/source` | the PSP part: start-up, timing, input, graphics chip, sound output, sound driver, settings |
| `psp/buttons` | kernel module for the music-note button |
| `tools` | build steps and test helpers |

## The game's code on another processor

The game was written for the GBA's ARM processor and compiled with its rules: every structure is aligned and sized to
4 bytes (`-mstructure-size-boundary=32`), chars are unsigned, enums as small as their values. MIPS has no switch for
the first rule, so `tools/struct_align.pl` adds `aligned(4)` to every structure and union in the preprocessed source.
`tools/compare_structs.py` checked all 651 types against the ARM build: same sizes and offsets.

pret's data objects (tables, pictures, songs) are ARM objects with only data in them. `tools/arm2mips.py` relabels them
as MIPS: the relocation they use (a 32-bit address) has the same number on both. Songs get self-relative jump targets
(`tools/port_song.py`).

The PSP faults on unaligned word accesses where the GBA ignored the low bits; a few buffers had to be aligned
(`tools/cast_align.sh` lists every cast to a stricter type).

## Memory

About 29 MB of the program is read-only game data. In the EBOOT it would be in memory twice while the system loads it,
so `tools/split_data.py` cuts it into `game.dat`, which is read to its fixed place at start. Only the 64 MB models have
room.

## The ROM's data (`port/core/romdata.c`, `tools/rom_scrub.py`, `tools/romdata_bin.py`)

Every stretch of the game's objects that is the ROM's own bytes is zeroed before the link. `romdata.bin` lists, for
the linked program, where each stretch goes and where it is in the ROM, sorted by ROM position; at start the ROM is
read once from start to end and the stretches are copied to their places. Sections the ROM fills completely take no
space in `game.dat`. Mergeable string sections lose their merge flag when zeroed, or the linker would fold the zeroed
strings together.

## Picture (`psp/source/psp_ge.c`)

The 3DS port describes each picture as a list of rectangles (`port/core/gpulist.c`): backgrounds cached as 8-bit
textures with palettes, sprites as 16-bit textures. The PSP's graphics chip draws that list. The frame buffer's alpha
bit marks the GBA's second blend target. The software renderer (`port/core/ppu.c`) draws what the list cannot, and in
the test build every picture is compared with it.

## Sound (`psp/source/m4a_driver.c`, `psp_audio.c`)

The game's sound driver is half C, half ARM assembly (`m4a_1.s`). The assembly half is rewritten in C, with output
identical sample for sample (checked with `tools/test_sound.sh` against the 3DS port's ARM build). Output runs in its
own thread at 16 kHz.

## Scaling (`psp/source/xbrz.c`)

*xBRZ* runs on the CPU. Pictures and results lie in buffers that wrap around, at the place their background has in the
world, so scrolling moves the window and not the pixels. Only 8x8 blocks that changed or came into view are filtered;
when time runs out, the rest show plain pixels for a picture or two.
