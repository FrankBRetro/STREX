#!/bin/sh
# Copyright (c) 2026 Francis C Bullen. MIT licence (see LICENSE).
# STREX IPC test: REXXD, two copies of tests/rxhost (RXTEST.1 and .2)
# and tests/ipc.rex.   Usage: sh tests/ipc.sh build
B=$(cd "$1" && pwd)
T=$(cd "$(dirname "$0")" && pwd)
STREX_DIR=$(mktemp -d /tmp/strexipc.XXXXXX); export STREX_DIR
"$B/rexxd" & RD=$!
n=0; while [ ! -S "$STREX_DIR/REXXD" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
"$B/rxhost" > "$STREX_DIR/h1.txt" & H1=$!
n=0; while [ ! -s "$STREX_DIR/h1.txt" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
"$B/rxhost" > "$STREX_DIR/h2.txt" & H2=$!
n=0; while [ ! -s "$STREX_DIR/h2.txt" ] && [ $n -lt 50 ]; do sleep 0.1; n=$((n+1)); done
out=$(timeout 20 "$B/rx" "$T/ipc.rex" "$B/rxhost > /dev/null" < /dev/null 2>&1; echo "rc=$?")
names="$(cat "$STREX_DIR/h1.txt") $(cat "$STREX_DIR/h2.txt")"
n=0; while kill -0 $H1 2>/dev/null || kill -0 $H2 2>/dev/null; do
    n=$((n+1)); [ $n -gt 20 ] && { kill $H1 $H2 2>/dev/null; echo "FAIL: hosts did not quit"; }
    [ $n -gt 20 ] && break; sleep 0.1
done
kill $RD 2>/dev/null; wait $RD 2>/dev/null
rm -rf "$STREX_DIR"
fail=0
[ "$names" = "RXTEST.1 RXTEST.2" ] || { echo "FAIL: port names: $names"; fail=1; }
if [ "$out" != "$(cat "$T/ipc.exp")" ]; then
    echo "FAIL: ipc.rex"; echo "$out" | diff "$T/ipc.exp" - | head -20; fail=1
fi
[ $fail -eq 0 ] && echo "ipc: passed"
exit $fail
