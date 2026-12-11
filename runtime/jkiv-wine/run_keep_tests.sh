#!/bin/bash
# jkiv-wine-3 host tests for the decommit hysteresis (run in WSL).
#   off = identical: op traces of the original and the patched pw_wine_dmem.c
#   (keep never on, and keep configured with cap 0) match for 3 seeds;
#   func / fuzz / threads with keep on, plain + ASan + TSan;
#   red control: the patched source without the recommit zeroing must fail.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
PS5=${PS5:-$HOME/orbis-win-host-bootstrap/prospero-win-108194e/wine/ps5}
GLUE=${GLUE:-$HOME/jkiv-wine2/rtfix/src/pw_wine_dmem_glue_ps4.c}
W=${W:-$HOME/jkiv-wine2/w3/test}
mkdir -p "$W/orig" "$W/keep"
cp "$PS5/pw_wine_dmem.c" "$PS5/pw_wine_dmem.h" "$W/orig/"
python3 -B "$HERE/apply_keep.py" "$PS5/pw_wine_dmem.c" "$PS5/pw_wine_dmem.h" "$GLUE" "$W/keep"
CC=${CC:-clang-18}
FL="-std=c11 -O1 -g -Wall -Wextra -Werror -D_GNU_SOURCE -pthread"
$CC $FL -DORIG -I"$W/orig" "$HERE/test_dmem_keep.c" "$W/orig/pw_wine_dmem.c" -o "$W/t_orig"
for v in plain asan tsan red; do
    case $v in
        plain) X="" ;;
        asan) X="-fsanitize=address,undefined -fno-omit-frame-pointer" ;;
        tsan) X="-fsanitize=thread" ;;
        red) X="-DPW_DMEM_KEEP_RED_NO_ZERO" ;;
    esac
    $CC $FL $X -I"$W/keep" "$HERE/test_dmem_keep.c" "$W/keep/pw_wine_dmem.c" -o "$W/t_$v"
done
for s in 1 7 12345; do
    "$W/t_orig" trace $s > "$W/trace_orig_$s"
    "$W/t_plain" trace $s > "$W/trace_keep_$s"
    "$W/t_plain" trace0 $s > "$W/trace_cfg0_$s"
    cmp "$W/trace_orig_$s" "$W/trace_keep_$s"
    cmp "$W/trace_orig_$s" "$W/trace_cfg0_$s"
    echo "off identical seed $s: $(wc -l < "$W/trace_orig_$s") ops, $(sha256sum < "$W/trace_orig_$s" | cut -c1-16)"
done
for v in plain asan tsan; do
    echo "== $v"
    "$W/t_$v" func
    for s in 1 2 3; do "$W/t_$v" fuzz $s 20000; done
    "$W/t_$v" threads
done
echo "== switch (env PW_DECOMMIT_KEEP over file pw_decommit_keep)"
sed -n '/^extern const char \*config_dir;   \/\* ntdll loader.c/,/^void __wine_ps5_dmem_region/p' "$W/keep/pw_wine_dmem_glue_ps4.c" | sed '$d' | grep -v "^extern const char \*config_dir" > "$W/keep_switch.inc"
grep -q jkiv_decommit_keep_configure "$W/keep_switch.inc"
mkdir -p "$W/prefix"
for v in plain asan; do
    X=$([ $v = asan ] && echo "-fsanitize=address,undefined" || true)
    $CC $FL $X -Wno-unused-function -I"$W" "$HERE/test_keep_switch.c" -o "$W/t_switch_$v"
    "$W/t_switch_$v" "$W/prefix"
done
echo "== red control (no zeroing on recommit): must FAIL"
if "$W/t_red" func 2> "$W/red.err"; then echo "RED CONTROL PASSED - test is blind"; exit 1; fi
echo "red func failed as expected: $(head -1 "$W/red.err")"
if "$W/t_red" fuzz 1 20000 2> "$W/red2.err"; then echo "RED FUZZ PASSED - test is blind"; exit 1; fi
echo "red fuzz failed as expected: $(head -1 "$W/red2.err")"
echo "ALL KEEP TESTS OK"
