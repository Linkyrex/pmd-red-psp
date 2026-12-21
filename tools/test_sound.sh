#!/bin/bash
# test_sound.sh: plays many songs and sound effects in the ARM reference build, once with the
# original assembly driver and once with psp/source/m4a_driver.c, and compares the sound.
# Needs PORT=<a pmd-red-3ds checkout> with its ARM harness built (make harness there), arm-none-eabi-gcc.
cd "$(dirname "$0")/.." || exit 1
ROOT=$PWD; PORT=${PORT:?PORT=<pmd-red-3ds checkout>}; UP=$PORT/build/upstream; W=$ROOT/build/sound; mkdir -p "$W"
ARCH="-marm -march=armv6k+fp -mtune=mpcore -mfloat-abi=hard -mtp=soft"
set -e
arm-none-eabi-gcc $ARCH -mstructure-size-boundary=32 -O2 -g -w -fwrapv -fno-strict-aliasing -iquote "$UP/include" -iquote "$PORT/port/decomp" \
    -DMODERN=1 -DPLATFORM_3DS -c psp/source/m4a_driver.c -o "$W/m4a_driver.o"
cd "$PORT"
OBJS=$( (find build/core build/harness build/game/data build/game/songs -name '*.o'; find build/game -name '*.o' -not -path '*/data/*' -not -path '*/songs/*'; find build/game/data -name '*.o') | sort -u | grep -vE 'core/(m4a_1|stamp)\.o')
echo $OBJS > "$W/objs.rsp"
arm-none-eabi-gcc -marm -march=armv5te+fp -mfloat-abi=hard -nostartfiles -T port/harness/harness.ld -L port -Wl,--no-warn-rwx-segments \
    -o "$W/c.elf" "$W/m4a_driver.o" @"$W/objs.rsp" -lm -lc -lnosys -lgcc 2> "$W/link.log" || { grep -vE 'not implemented|in function' "$W/link.log" | head; exit 1; }
run() { # name elf songs...
    local n=$1 e=$2; shift 2; local a=() f=200
    for s in "$@"; do a+=(--song $f:$s); f=$((f + 220)); done
    timeout 500 python3 tools/harness.py "$e" --frames $f --out "$W/$n" --wav "$W/$n.wav" "${a[@]}" > "$W/$n.txt" 2>&1
}
export -f run; export W
set +e
A=$(seq 1 4 60) B=$(seq 2 5 110) C=$(seq 300 17 600) D=$(seq 601 23 930)
([ -f "$W/asm1.wav" ] || run asm1 build/pmd-red-harness.elf $A $C & run c1 "$W/c.elf" $A $C & [ -f "$W/asm2.wav" ] || run asm2 build/pmd-red-harness.elf $B $D & run c2 "$W/c.elf" $B $D & wait)
for i in 1 2; do
    tail -n1 "$W/asm$i.txt" "$W/c$i.txt"
    ls -l "$W/asm$i.wav" "$W/c$i.wav" | awk '{print $5, $9}'
    cmp "$W/asm$i.wav" "$W/c$i.wav" && echo "run $i: identical"
done
