#!/usr/bin/env bash
# Host tests of the A2 fast-wait core: plain -O2, ThreadSanitizer, ASan+UBSan. Run in WSL from any dir.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
inc=${PW_SYNC_INCLUDE:-$HOME/orbis-win-host-bootstrap/native247-wine-source/include/wine}
out=${TMPDIR:-/tmp}/jkiv-wine2-tests
mkdir -p "$out"
cc=${CC:-clang-18}
for v in plain tsan asan; do
    case $v in
        plain) f="-O2" ;;
        tsan)  f="-O1 -g -fsanitize=thread" ;;
        asan)  f="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all" ;;
    esac
    $cc -std=gnu11 -Wall -Wextra -Werror $f -I"$here" -I"$inc" "$here/test_fastwait.c" -o "$out/t-$v" -lpthread
    echo "== $v"
    # objects are never freed on purpose (server cells live forever), so leak reports are off
    TSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=detect_leaks=0 "$out/t-$v"
done
echo "== gating"
python3 -I "$here/check_a2_gating.py" "$HOME/orbis-win-host-bootstrap/native288-spin260/src" \
    "$HOME/orbis-win-host-bootstrap/native247-wine-source/server/event.c"
