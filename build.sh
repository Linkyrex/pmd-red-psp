#!/bin/bash
# Builds build/pbp/{EBOOT.PBP,buttons.prx,game.dat}. No ROM needed: pret's
# tools are built with a stand-in ROM of zeros, and the game reads its data
# from the player's ROM at start. Uses installed tools ($PSPDEV and
# arm-none-eabi-gcc), else Docker.
#   ./build.sh            release build
#   ./build.sh --test     test build in build-test/ (button scripts, picture comparison)
set -e
cd "$(dirname "$0")"
DIR=build; ARGS=()
[ "$1" = "--test" ] && { DIR=build-test; ARGS=(TEST=1 OUT="$PWD/build-test"); shift; }
if command -v psp-gcc >/dev/null && command -v arm-none-eabi-gcc >/dev/null; then
    tools/bootstrap.sh
    if [ ! -f build/upstream/baserom.gba ]; then
        head -c 33554432 /dev/zero > build/upstream/baserom.gba
    fi
    if [ ! -d build/upstream/build/pmd_red_modern/data ]; then
        echo "Building pret's tools and data (a few minutes)"
        make upstream -j"${JOBS:-4}"
    fi
    make -j"${JOBS:-4}" "${ARGS[@]}" "$@"
    echo "Done: $DIR/pbp"
elif command -v docker >/dev/null; then
    docker build -q -t pmd-red-psp-toolchain tools/toolchain >/dev/null
    exec docker run --rm -u "$(id -u):$(id -g)" -e JOBS -e HOME=/tmp -v "$PWD:/src" -w /src pmd-red-psp-toolchain \
        ./build.sh $([ $DIR = build-test ] && echo --test) "$@"
else
    echo "Needs the PSP toolchain (https://pspdev.github.io) and arm-none-eabi-gcc, or Docker." >&2; exit 1
fi
