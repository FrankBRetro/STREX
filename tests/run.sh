#!/bin/sh
# Copyright (c) 2026 Francis C Bullen. MIT licence (see LICENSE).
# STREX regression tests: run every tests/*.rex that has a .out file and
# compare stdout (plus "rc=N") with it.  Usage: sh tests/run.sh build/rx
RX=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
cd "$(dirname "$0")" || exit 1
pass=0; fail=0
for t in *.rex; do
    b=${t%.rex}
    [ -f "$b.out" ] || continue
    opts=""; [ -f "$b.opt" ] && opts=$(cat "$b.opt")
    if [ -f "$b.in" ]; then out=$("$RX" $opts "$t" < "$b.in" 2>&1; echo "rc=$?")
    else out=$("$RX" $opts "$t" < /dev/null 2>&1; echo "rc=$?"); fi
    rm -f iotest.tmp
    if [ "$out" = "$(cat "$b.out")" ]; then pass=$((pass+1))
    else
        fail=$((fail+1)); echo "FAIL: $t"
        echo "$out" | diff "$b.out" - | head -20
    fi
done
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
