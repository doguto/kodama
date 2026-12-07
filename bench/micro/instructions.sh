#!/bin/bash
# callgrind で 1 tick あたりの命令数を数える。VM でも決定的で、壁時計より比較に向く
# usage: instructions.sh <bench_micro> [cases...]   -> "<case> <命令数/tick>"
BIN=$1; shift
CASES="$@"; [ -z "$CASES" ] && CASES=$($BIN --list)
N=20000
for c in $CASES; do
  out=$(valgrind --tool=callgrind --collect-atstart=no --callgrind-out-file=/dev/null $BIN --ir $c $N 2>&1 | grep -E "Collected" | awk '{print $4}')
  echo "$c $(awk -v a=$out -v n=$N 'BEGIN{printf "%.1f", a/n}')"
done
