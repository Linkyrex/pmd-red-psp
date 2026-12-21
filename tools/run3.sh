#!/bin/bash
# run3.sh <seconds>: the adventure on the strict, the comparison and the shift-check build, each result printed when it is there
cd "$(dirname "$0")/.."
(BIN=PPSSPPHeadless.strict T=200 ./test.sh adv $1 --cpu=interpreter > run/adv.txt 2>&1; echo "adv done") &
(T=300 ./test.sh adv-cmp $1 > run/adv-cmp.txt 2>&1; echo "adv-cmp done") &
(BUILD=build-ub T=300 ./test.sh adv-ub $1 > run/adv-ub.txt 2>&1; echo "adv-ub done") &
wait
for t in adv adv-cmp adv-ub; do echo "== $t"; awk '!s[$0]++' run/$t.txt | grep -E "bot|wrong|ub\]|save|FATAL|strict|end" | grep -vE " 0 wrong" | cut -c1-200 | tail -40; tail -1 run/$t/ms/PSP/GAME/PMDRED/pmd.log; done; head -5 run/adv/strict.txt
for t in adv adv-cmp adv-ub; do python3 tools/partial.py $t; done; python3 tools/cmpsheet.py adv-cmp
