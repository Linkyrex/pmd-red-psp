# Building

`./build.sh` uses the [PSP toolchain](https://pspdev.github.io) and `arm-none-eabi-gcc` if both are in the `PATH`,
else it creates a Docker image with them (`tools/toolchain/Dockerfile`) and builds in there. No ROM is needed.

What it does:

1. `tools/bootstrap.sh`: fetches [pret/pmd-red](https://github.com/pret/pmd-red) at the commit in `upstream.lock` into
   `build/upstream` and applies `patches/pmd-red.patch`.
2. Puts 32 MiB of zeros there as `baserom.gba` (if there is no ROM) and runs `make upstream`: pret's own build, for its
   tools and its data objects. Its final link fails on the patched code; that is expected, only the objects are used.
3. `make`: compiles the game's C for the PSP, relabels pret's ARM data objects as MIPS, zeroes every stretch that is the
   ROM's data (`tools/romdata.list.xz` says where) and links `build/pbp/`.

```sh
JOBS=8 ./build.sh                       # parallel jobs, default 4
./build.sh ART=/src/my-art              # own menu art: ICON0.PNG (144x80) and PIC1.PNG (480x272) in that folder
./build.sh --test                       # see TESTING.md
```

With Docker, paths must be inside this folder and start with `/src/`.

## What goes on the memory card

`PSP/GAME/PMD_RED/` gets `EBOOT.PBP`, `buttons.prx`, `game.dat` (the game's tables and pictures as the program expects
them, with the ROM's bytes zeroed) and `romdata.bin` (where each zeroed stretch comes from in the ROM), plus the
player's `.gba`.

## Personal build and the ROM list

With your ROM as `build/upstream/baserom.gba`:

```sh
make PERSONAL=1       # game.dat with the ROM's data in it, no romdata.bin; for yourself only, never share it
make romdata-list     # remake tools/romdata.list.xz: needed after any change to the game's code or data
```

`tools/romdata.list.xz` holds only positions: object, section, offset, ROM offset, length, and a checksum of the ROM's
bytes. It fits objects built exactly as it was made: same compilers (pinned in the Dockerfile), same pret commit,
same patch. If the checksum does not match at start, the port says the ROM is not the right one.

`python3 tools/check_no_rom.py <rom> build/pbp/*` looks for the ROM's data in files before they are shared.
