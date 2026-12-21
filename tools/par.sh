#!/bin/bash
# par.sh <seconds> <test|strict:test>...: tests side by side, then a summary of each
cd "$(dirname "$0")/.."; S=$1; shift
for a in "$@"; do t=${a#strict:}
  if [ "$a" != "$t" ]; then BIN=PPSSPPHeadless.strict ./test.sh $t $S --cpu=interpreter > run/$t.txt 2>&1 &
  else ./test.sh $t $S > run/$t.txt 2>&1 & fi
done; wait
for a in "$@"; do t=${a#strict:}; echo "== $a"; L=run/$t/ms/PSP/GAME/PMDRED/pmd.log
  grep -E "cmp|FATAL|ub\]|save|floor|end$" $L | awk '!s[$0]++' | cut -c1-200 | tail -${N:-8}; grep xbrz $L | grep filtered | tail -2; grep "\[perf\]" $L | tail -2 | cut -c1-230; grep strict run/$t.txt; done
