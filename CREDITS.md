# Credits

| Project | What this port takes from it | License |
|---|---|---|
| [pret/pmd-red](https://github.com/pret/pmd-red) | the decompilation: fetched at the commit in `upstream.lock` and patched with `patches/pmd-red.patch`; `psp/source/m4a_driver.c` is its sound driver's assembly half in C | none stated |
| [pmd-red-3ds](https://github.com/nibbles517/pmd-red-3ds) by nibbles517 | direct base (commit `8756b18`): the platform core in `port/`, its changes to the game in `patches/pmd-red.patch`, `tools/rom_scrub.py`, `tools/port_song.py` | none stated |
| [Twin Embers](https://github.com/alex61194/twin-embers) by alex61194, [pokeemerald-3Ds-dualscreen](https://github.com/ZallaxDev/pokeemerald-3Ds-dualscreen) by ZallaxDev | the 3DS porting approach pmd-red-3ds follows | see project |
| NDS Music Player | its core in `port/ndsmusic`, from pmd-red-3ds (DS music; not reachable on the PSP) | see project |
| [The Minish Cap for PSP](https://github.com/Linkyrex/minish-cap-psp) | the PSP side: music-note module `psp/buttons`, settings menu, filters, scanlines, colour correction, sound output, test setup and emulator patch | GPL-3.0-or-later |
| [xBRZ](https://sourceforge.net/projects/xbrz/) by Zenju | the algorithm of the xBRZ filter in `psp/source/xbrz.c` | GPL-3.0 |
| [PSPDEV / PSPSDK](https://github.com/pspdev) | toolchain and system libraries; `psp/psp.ld` is its linker script, adapted | see project |

New in this repository: everything in `psp/`, the tools that make the game's ARM build fit the PSP's processor
(`tools/struct_align.pl`, `tools/compare_structs.py`, `tools/arm2mips.py`, `tools/split_data.py`,
`tools/romdata_bin.py`) and the tests. Changes to the 3DS port's code in `port/` are marked `PLATFORM_PSP` where they
differ by platform.
