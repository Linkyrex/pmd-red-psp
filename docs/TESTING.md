# Testing

`./build.sh --test` builds `build-test/pbp/`. With an `autoplay.txt` next to `EBOOT.PBP` it plays a script: one line
per command, numbers are game ticks (60 per second), buttons are PSP button bits in hex.

```
compare                 compare every picture: graphics chip against software renderer, differences to pmd.log
software                draw with the software renderer only
1350 8 8                from tick 1350 hold Start (0x8) for 8 ticks
bot 3000 9000           from tick 3000 to 9000 the 3DS port's bot plays (walks to items and stairs, fights)
layers 1f               only these layers (bits: BG0-BG3, sprites), for renderer tests
shot 1500               write the screen to shot01500.raw (480x272, 16 bit 5551)
end 4000                quit
```

PSP buttons: Select 1, Start 8, Up 10, Right 20, Down 40, Left 80, L 100, R 200, Triangle 1000, Circle 2000, Cross 4000,
Square 8000, music note 800000.

## Emulator

`tools/emulator/` has a patch for [PPSSPP](https://github.com/hrydgard/ppsspp) (commit in `ppsspp-commit.txt`) that
makes it as strict as a real PSP: it reports each unaligned access and each floating-point operation that would trap.
Build `PPSSPPHeadless` once normally (`PPSSPPHeadless.fast`) and once with the patch (`PPSSPPHeadless.strict`), put both
in a folder and run in a Docker image that can start them (default name `ppsspp-run`):

```sh
EMU=/path/to/that/folder ROM=/path/to/your.gba BUILD=build-test ./test.sh quick 600
BIN=PPSSPPHeadless.strict ... ./test.sh adv 3600 --cpu=interpreter   # every STRICT line is a crash on hardware
```

`test.sh <name> <seconds>` plays `tests/<name>.txt` (with `tests/<name>.ini` added to `settings.ini`), and prints the end
of `pmd.log` and the number of strict reports. Results are in `run/<name>/`: `pmd.log`, `shot*.png`, `emu.log`.
Resolve an address with `psp-addr2line -f -e build-test/pmd.elf <pc>`. Some scripts start from a save
(`tests/<name>.sav`) that is not in this repository: make your own with the scripts before them.

Helpers: `tools/par.sh` runs tests side by side, `tools/run3.sh` the long adventure on the strict, the comparing and
the `UB=1` build (shifts by 32 or more and divisions by zero, which give different results on ARM and MIPS),
`tools/cmpsheet.py` shows chip picture, software picture and their differences.
