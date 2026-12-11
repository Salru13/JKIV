#!/usr/bin/env bash
# Rebuild the native248 ntdll (13) + wineserver (+5) shim objects (gone from the host) with the original recipe
# (orbis-win-9749fcd/scripts/prx-ps4.sh steps 1, 1b, 2, 3) into $OUT/prx/{obj,heap}.
# Proof of correctness is the control relink (relink_a2.sh control): it must reproduce the shipped ELF.
set -euo pipefail
B=$HOME/orbis-win-host-bootstrap
gladius=$B/orbis-win-9749fcd
root=$gladius/prospero-win
CC=$gladius/build/ps4-wine-sdk/bin/prospero-clang
OUT=${1:-$HOME/jkiv-wine2/n248}
OPT_FROM=${2:-$HOME/jkiv-wine2/rtfix/build-out/control/candidate.elf}
export OO_PS4_TOOLCHAIN=$gladius/sdk/orbis-sdk-v1/sdk PW_SHARED_LIBC=1
prx=$OUT/prx
mkdir -p "$prx/obj" "$prx/heap"
for unit in pw_wine_prx pw_wine_dl pw_wine_dl_libc pw_wine_compat pw_wine_compat_libc \
        pw_wine_threads pw_wine_threads_libc pw_wine_sink pw_wine_cwd pw_wine_cwd_libc; do
    $CC -DPW_WINE_PRX_BUILD -std=gnu11 -O2 -Wall -Wextra -Werror -fPIC -I"$gladius/src/freebsd-compat" \
        -c "$root/wine/ps5/$unit.c" -o "$prx/obj/$unit.o"
done
for unit in pw_wine_heap pw_wine_heap_libc; do
    $CC -std=c11 -O2 -Wall -Wextra -Werror -fPIC -c "$root/wine/ps5/$unit.c" -o "$prx/heap/$unit.o"
done
$CC -std=c11 -O2 -Wall -Wextra -Werror -fPIC -c "$root/wine/ps5/pw_wine_dmem.c" -o "$prx/heap/pw_wine_dmem.o"
sink_exports=""
for s in pw_wine_set_menu pw_wine_menu pw_wine_set_pad_at pw_wine_rumble_at \
        pw_wine_pad_at pw_wine_set_rumble_at pw_wine_pads_wanted pw_wine_pad_changes; do
    grep -q -E "^[a-z_0-9 ]+[ *]$s\(" "$root/wine/ps5/pw_wine_sink.c" && sink_exports="$sink_exports $s"
done
python3 "$root/tools/gen_prx_descriptor.py" "$prx/obj/ntdll_desc.c" \
    __wine_main pw_wine_dl_adopt dlopen dlsym dlerror \
    pw_wine_heap_stats pw_wine_heap_malloc pw_wine_heap_free \
    pw_wine_heap_calloc pw_wine_heap_realloc pw_wine_heap_memalign \
    pw_wine_dl_open pw_wine_dl_sym pw_wine_dl_close pw_wine_dl_error \
    pw_wine_dl_configure \
    pw_wine_set_present_sink pw_wine_post_input pw_wine_sink_stats \
    pw_wine_present pw_wine_next_input pw_wine_input_fd \
    pw_wine_set_pad pw_wine_rumble pw_wine_pad pw_wine_set_rumble \
    pw_wine_set_audio_sink pw_wine_audio_available pw_wine_audio_output \
    __wine_virtual_stats __wine_virtual_fault_top __wine_ps5_set_output_sink \
    __wine_ps5_memory_stats __wine_ps5_wait_for_exec_migration pw_cwd_set \
    __wine_ps5_set_segv_hook __wine_ps5_set_segv_unresolved_hook \
    pw_wine_set_display_release pw_wine_release_display pw_ps4_setenv pw_wine_dl_addr \
    $sink_exports \
    --optional-from "$OPT_FROM" --nm llvm-nm-18 \
    --optional-export __wine_prospero_native_wow64_caps \
    --optional-export __wine_prospero_native_profile_sample
$CC -std=gnu11 -O2 -fPIC -I"$root/wine/ps5" -c "$prx/obj/ntdll_desc.c" -o "$prx/obj/ntdll_desc.o"
$CC -std=gnu11 -O2 -fPIC -c "$gladius/src/native/pw_prx_env_ps4.c" -o "$prx/obj/pw_prx_env_ps4.o"
$CC -std=gnu11 -O2 -Wall -Wextra -Werror -fPIC -c "$gladius/src/native/pw_pthread_stack_ps4.c" \
    -o "$prx/obj/pw_pthread_stack_ps4.o"
# wineserver shims (prx-ps4.sh 1b, 2, 3)
$CC -std=c11 -O2 -Wall -Wextra -Werror -fPIC -I"$root/wine/ps5" \
    -c "$gladius/src/native/pw_wineserver_heap_ps4.c" -o "$prx/heap/pw_wineserver_heap_ps4.o"
server_exports=""
grep -q "pw_wineserver_guest_exit_pending" "$B/native247-wine-source/server/request.c" &&
    server_exports="pw_wineserver_guest_exit_pending"
python3 "$root/tools/gen_prx_descriptor.py" "$prx/obj/wineserver_desc.c" \
    pw_wineserver_connect pw_wine_thread_register pw_wine_thread_unregister \
    pw_wineserver_call_direct pw_wineserver_try_fast_mutex \
    pw_wineserver_mutex_backend pw_wineserver_sync_backend pw_cwd_share_changes \
    $server_exports
$CC -std=gnu11 -O2 -fPIC -I"$root/wine/ps5" -c "$prx/obj/wineserver_desc.c" -o "$prx/obj/wineserver_desc.o"
$CC -std=gnu11 -O2 -Wall -Wextra -Werror -fPIC -DPW_WINESERVER_STACKSIZE_PASSTHROUGH=1 \
    -c "$gladius/src/native/pw_pthread_stack_ps4.c" -o "$prx/obj/pw_wineserver_stack_ps4.o"
ls "$prx/obj" "$prx/heap" | wc -l
