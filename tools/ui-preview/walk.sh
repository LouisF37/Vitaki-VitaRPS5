#!/usr/bin/env bash
# Opens every screen of the menus and presses buttons at random through them (a PC, no Vita). Fails when a
# screen cannot be drawn, reads memory it should not, or never ends. The pictures stay in
# build-ui-preview/shots.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT/build-ui-preview" || exit 1
export ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1
rm -rf shots
mkdir -p shots
failed=0
walk() { # scenario, consoles
    if timeout 300 ./preview "$1" shots "$2" > walk.log 2>&1; then
        echo "ok    $1"
    else
        echo "FAILED $1 (status $?)"
        tail -n 25 walk.log
        failed=1
    fi
    grep -E "PNG not found" walk.log && failed=1
}
for s in all tabs helps controller connecting fail failcard pin add options picker signin signed logs update \
    passcode streammenu stopped autotest tests weakwifi sessions comfort; do
    walk "$s" 1
done
walk empty 0
walk away 2
for seed in 1 2 3; do walk "monkey-$seed" 1; done
echo "$(ls shots | wc -l) pictures"
exit $failed
