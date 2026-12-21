# Contributing

- Bug reports: PSP model, firmware, port version, steps, `pmd.log` (`log=1` in `settings.ini`).
- Never attach or commit ROMs, `game.dat` from a personal build (`make PERSONAL=1`), saves with personal names, or
  graphics and music taken from the game.
- PSP-only changes belong in `psp/`. Changes in `port/` go behind `PLATFORM_PSP` unless they fix something for every
  platform. Changes to the game itself go into `patches/pmd-red.patch` (commit in `build/upstream`, then
  `git -C build/upstream diff <commit in upstream.lock> > patches/pmd-red.patch`).
- A change to the game's code or data changes where its ROM data lies: remake `tools/romdata.list.xz` with
  `make romdata-list` (needs the real ROM as `build/upstream/baserom.gba`). Then build once with the ROM and once from
  a fresh clone without it: `python3 tools/compare_scrub.py build/scrub/game <clone>/build/scrub/game` must find no
  difference, or some of the ROM's data is not in the list.
- Before a pull request: `./build.sh` and `./build.sh --test` must pass; for renderer changes also run the picture
  comparison in [docs/TESTING.md](docs/TESTING.md).
- Releases: raise `VERSION`, add its section to `CHANGELOG.md`, push a tag `v<VERSION>`: the workflow builds and releases
  the zip.
