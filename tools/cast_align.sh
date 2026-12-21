#!/bin/bash
# cast_align.sh: lists every cast in the game to a type of stricter alignment (build container)
cd "$(dirname "$0")/.." && UP=${UPSTREAM:-$PWD/build/upstream}; export UP ROOT=$PWD
one() { psp-gcc -E -iquote $UP/include -iquote $ROOT/port/decomp -Wno-trigraphs -DMODERN=1 -DPLATFORM_3DS -DPLATFORM_PSP -fshort-enums -funsigned-char $1 \
  | perl -0777p $ROOT/tools/struct_align.pl > /tmp/$$.i; (cd $UP; tools/preproc/preproc /tmp/$$.i charmap.txt) | psp-gcc -G0 -funsigned-char -fshort-enums -O1 -Wcast-align=strict -x cpp-output -c - -o /dev/null 2>&1 | grep -A2 'cast increases'; rm -f /tmp/$$.i; }
export -f one
find $UP/src -name '*.c' -not -name '*.inc.c' -not -path '*/data/*' -not -name 'libisagbprn.c' -print0 | xargs -0 -n1 -P2 bash -c 'one "$0"' > build/cast_align.txt
grep -c 'cast increases' build/cast_align.txt
