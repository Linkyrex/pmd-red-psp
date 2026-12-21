#!/bin/bash
# test.sh <name> <max seconds> [emulator options]: runs the test build in the emulator with
# BUILD=<folder>, NAME=<result folder>;
# tests/<name>.txt as button script; BIN=PPSSPPHeadless.strict reports what a real PSP would not forgive
cd "$(dirname "$0")" || exit 1
EMU=${EMU:?EMU=<folder with PPSSPPHeadless.fast/.strict, see docs/TESTING.md>}; BIN=${BIN:-PPSSPPHeadless.fast}
D=run/${NAME:-$1}; rm -rf "$D"; G=$D/ms/PSP/GAME/PMDRED; mkdir -p "$G"
cp ${BUILD:-build}/pbp/EBOOT.PBP "$G/"; ln ${BUILD:-build}/pbp/game.dat "$G/" 2>/dev/null || cp ${BUILD:-build}/pbp/game.dat "$G/"
cp "${BUILD:-build}/pbp/buttons.prx" "$G/"; [ -f "${BUILD:-build}/pbp/romdata.bin" ] && cp "${BUILD:-build}/pbp/romdata.bin" "$G/" && ln "${ROM:-build/upstream/baserom.gba}" "$G/game.gba"; cp "tests/$1.txt" "$G/autoplay.txt"; echo log=1 > "$G/settings.ini"; [ -f "tests/$1.ini" ] && cat "tests/$1.ini" >> "$G/settings.ini"; [ -f "tests/$1.sav" ] && cp "tests/$1.sav" "$G/pmd-red-1.sav"
N=pmdtest-${NAME:-$1}; (sleep $(($2 + 60)); docker kill $N >/dev/null 2>&1) & K=$!
docker run --rm --name $N -v "$PWD:/w" -v $EMU:/emu:ro -w /w ${PPSSPP_IMAGE:-ppsspp-run} /emu/$BIN --memstick=/w/$D/ms --graphics=software --timeout=$2 $3 /w/$G/EBOOT.PBP > "$D/emu.log" 2>&1
pkill -P $K 2>/dev/null; kill $K 2>/dev/null; wait $K 2>/dev/null
tail -"${T:-15}" "$G/pmd.log" 2>/dev/null; tail -"${E:-6}" "$D/emu.log" | cut -c1-250
grep STRICT "$D/emu.log" | sed -E 's/.*STRICT/STRICT/' | sort -u > "$D/strict.txt"; echo "strict reports: $(wc -l < "$D/strict.txt")"
python3 - "$G" <<'P'
import sys, glob, struct, zlib
for f in sorted(glob.glob(sys.argv[1] + '/shot*.raw')):
    d = open(f, 'rb').read(); raw = bytearray()
    for y in range(272):
        raw.append(0)
        for x in range(480):
            v, = struct.unpack_from('<H', d, (y * 480 + x) * 2)
            raw += bytes(((v & 31) * 255 // 31, (v >> 5 & 31) * 255 // 31, (v >> 10 & 31) * 255 // 31))
    c = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    open(f[:-3] + 'png', 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', 480, 272, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(bytes(raw))) + c(b'IEND', b''))
P
