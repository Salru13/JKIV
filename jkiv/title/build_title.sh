#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Copyright 2026 XxXJoker13XxX and contributors
#
# Build the JKIV title (eboot.bin + sce_module/relocated_wine_app.prx) in
# WSL from the bench title tree native298-package277 (read-only input), the
# same way JkFlow builds BLUR00001 (JkFlow-export/title/README.md):
#
#   1. bake the launcher font and run the launcher host tests;
#   2. prepare $JK_TITLE_OUT: copy orbis/ and prospero/ of the base tree
#      (symbolic links kept), add launcher/src + the baked font +
#      jk_title_host.inc, apply title-jkiv.patch, check the patched file;
#      only the folders this script makes are replaced (deltas/, seed/,
#      package/ and anything else in $JK_TITLE_OUT stay);
#   3. run the base tree's build-relocatable-wine-ps4.sh with JKIV's
#      title id, the Blur seed off.
#
#   JK_BUILD=r22 jkiv/title/build_title.sh   (JK_SKIP_TESTS=1 skips step 1)
#
# Nothing outside $JK_TITLE_OUT is written; nothing is sent to a console.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
launcher="$(cd "$here/../launcher" && pwd)"
B="${JK_BOOTSTRAP:-$HOME/orbis-win-host-bootstrap}"
BASE="$B/native298-package277"
OUT="${JK_TITLE_OUT:-$B/jkiv-title-r1}"
UROOT="${JK_BASE_UROOT:-$B/mwbench-package002/base/uroot}"      # extracted bench package 282 payload
TITLE_ID="${TITLE_ID:-JKIV00001}"
BASE_MAIN_SHA=d4f56484184ee7c8a2f3f22ed71ef6f0f20ba01e0aa416ac6eb028e131cf43ed

# the build name ("JKIV 1.01 r22" in the log) is pinned here and in make_pkg.sh: a title without it is refused there anyway
[ "${JK_BUILD:-}" = "${JK_BUILD_PIN:-r22}" ] || { echo "build_title: JK_BUILD is '${JK_BUILD:-}', this release is ${JK_BUILD_PIN:-r22}" >&2; exit 1; }

say() { printf '== %s\n' "$*"; }
need() { [ -e "$1" ] || { echo "build_title: missing $1" >&2; exit 1; }; }
need "$BASE/orbis/scripts/build-relocatable-wine-ps4.sh"
need "$BASE/prospero/native/wine64_main.c"
need "$BASE/prospero/native/pw_diagnostics.c"
need "$UROOT/sce_module/libc.prx"
need "$UROOT/sce_module/libSceFios2.prx"
got=$(sha256sum "$BASE/prospero/native/wine64_main.c" | cut -d' ' -f1)
[ "$got" = "$BASE_MAIN_SHA" ] || { echo "build_title: base wine64_main.c is $got, want $BASE_MAIN_SHA" >&2; exit 1; }

if [ "${JK_SKIP_TESTS:-0}" != 1 ]; then
    say "launcher host tests"
    bash "$launcher/tests/run.sh"
else
    bash "$launcher/tools/bake_assets.sh" "$launcher/build/gen"
fi
need "$launcher/build/gen/jk_font_data.c"

say "prepare $OUT"
mkdir -p "$OUT"
for d in orbis prospero app-obj reloc-build tmp pkgout pkgout-base; do rm -rf "${OUT:?}/$d"; done
mkdir -p "$OUT/app-obj" "$OUT/reloc-build" "$OUT/tmp" "$OUT/prospero"
cp -a "$BASE/orbis" "$OUT/orbis"
for e in "$BASE"/prospero/* "$BASE"/prospero/.deps; do
    cp -a "$e" "$OUT/prospero/"
done
# src and native are real folders in the base tree: they are copies now, the rest stays linked
[ ! -L "$OUT/prospero/src" ] && [ ! -L "$OUT/prospero/native" ] || { echo "build_title: src/native are links" >&2; exit 1; }
cp "$launcher"/src/*.c "$launcher"/src/*.h "$OUT/prospero/src/"
# r13: the release badge's Ed25519 verify. prospero/third_party is a link into another tree (never written), so
# TweetNaCl goes to src/tweetnacl/ (not compiled on its own: src/jk_ed25519.c includes it)
mkdir -p "$OUT/prospero/src/tweetnacl"
cp "$launcher/third_party/tweetnacl/tweetnacl.c" "$launcher/third_party/tweetnacl/tweetnacl.h" "$OUT/prospero/src/tweetnacl/"
cp "$launcher/build/gen/jk_font.h" "$launcher/build/gen/jk_font_data.c" "$OUT/prospero/src/"
cp "$here/jk_title_host.inc" "$OUT/prospero/native/"
# the build name shown in About and the support bundle: JK_BUILD=r11 -> "JKIV 1.00 r11"
printf '#define JKIV_BUILD_ID "JKIV 1.01%s"\n' "${JK_BUILD:+ $JK_BUILD}" > "$OUT/prospero/native/jk_build.h"
# ps5log is a link into a shared tree: the patch edits it, so the title gets its own copy (the shared one stays as is)
if [ -L "$OUT/prospero/native/ps5log" ]; then
    rm "$OUT/prospero/native/ps5log"; cp -rL "$BASE/prospero/native/ps5log" "$OUT/prospero/native/ps5log"
fi
(cd "$OUT" && patch -p1 --no-backup-if-mismatch < "$here/title-jkiv.patch")
sha256sum "$OUT/prospero/native/wine64_main.c" "$OUT/prospero/native/pw_diagnostics.c" "$OUT/orbis/src/native/pw_wow_log_ps4.c" \
    "$OUT/prospero/native/jk_title_host.inc" > "$OUT/patched.sha256"
# the Wine library root is /data/JKIV/System
grep -q '#define JK_TITLE_DATA_ROOT "/data/JKIV/System"' "$OUT/prospero/native/wine64_main.c" || { echo "build_title: patch did not set the JKIV library root" >&2; exit 1; }
# 1.10 (2026-11-27): create-fself cuts 0x4d0 bytes off the PRX's last RW segment; an object there is
# not mapped and rtld refuses the module (title stuck on its start picture). A 16 KB unused .bss
# object linked LAST (PW_PRX_STUBS: after -lc++ in the prospero-clang shim) is what lands in that
# tail; create-fself counts it, being .bss. check_prx_tail.py proves it below.
printf 'char jk_bss_tail[0x4000] __attribute__((used, aligned(16)));\n' > "$OUT/jk-bss-tail.c"
rel="$OUT/orbis/scripts/build-relocatable-wine-ps4.sh"
grep -q '^"$CC" -shared -Wl,-Bsymbolic -Wl,-soname,relocated_wine_app.prx' "$rel" || { echo "build_title: PRX link line not found" >&2; exit 1; }
sed -i "s|^\"\$CC\" -shared -Wl,-Bsymbolic -Wl,-soname,relocated_wine_app.prx|\"\$CC\" -std=gnu11 -O2 -fPIC -fno-common -c \"$OUT/jk-bss-tail.c\" -o \"\$PRX_BUILD/jk-bss-tail.o\"\nPW_PRX_STUBS=\"\$PRX_BUILD/jk-bss-tail.o\" \"\$CC\" -shared -Wl,-Bsymbolic -Wl,-soname,relocated_wine_app.prx|" "$rel"
grep -q 'PW_PRX_STUBS="$PRX_BUILD/jk-bss-tail.o"' "$rel" || { echo "build_title: tail padding not added" >&2; exit 1; }

say "build (TITLE_ID=$TITLE_ID)"
cat > "$OUT/build-title.sh" <<EOF
#!/usr/bin/env bash
set -euo pipefail
base=$B
out=$OUT
export PATH="\$out/orbis/build/ps4-wine-sdk/bin:/usr/lib/llvm-18/bin:\$base/native248-build-wine/tools:\$base/private-bin:\$base/deps/rootfs/usr/bin:\$PATH"
# native248-platform is gone from the host (2026-12); the SDK shim's default (orbis-win-9749fcd/mesa-build) has the same orbis-compat
[ -d "\$base/native248-platform/orbis-compat" ] && export MESA_BUILD=\$base/native248-platform
export TITLE_ID=$TITLE_ID TITLE=JKIV PW_BUILD_ID=JKIV-1.00-$TITLE_ID PKG_VERSION=01.00
export PW_ROOT="\$out/prospero" PW_APP_OBJ="\$out/app-obj" PW_BUILD_ROOT="\$out/reloc-build"
export PW_MODULE_STUBS_DIR="$UROOT/sce_module"
export PW_EBOOT_NO_RELRO=1 PW_SPLIT_RUNTIME=0 PW_WINE64_WAIT_WATCHDOG=0 PW_WINE64_SERVER_DIRECT_OFF=0 PW_WINE64_HEAP_FLEXIBLE=0
export PW_PS4_ROOT="\$base/orbis-win-9749fcd" TMPDIR="\$out/tmp"
export PKG_OUT="\$out/pkgout" PKG_BASE_OUT="\$out/pkgout-base"
unset N245_SEED_DIR N245_SEED_END PW_SHARED_LIBC PW_MESA_ZINK_DIR PS4_NTDLL32_DLL PS4_KERNELBASE32_DLL PS4_IPHLPAPI32_DLL
bash "\$out/orbis/scripts/build-relocatable-wine-ps4.sh"
EOF
bash "$OUT/build-title.sh" 2>&1 | tee "$OUT/build.log"

need "$OUT/reloc-build/eboot.bin"
need "$OUT/reloc-build/prx/relocated_wine_app.prx"
# JKIV (design T2): the title (eboot + its PRX) names /data/prospero-win nowhere.
bad=$(strings -n 8 "$OUT/reloc-build/prx/relocated_wine_app.prx" "$OUT/reloc-build/eboot.bin" | grep -o '/data/prospero-win[^ ]*' | sort -u || true)
[ -z "$bad" ] || { echo "build_title: the title still names $bad" >&2; exit 1; }
python3 -I "$here/check_prx_tail.py" "$OUT/reloc-build/prx/app.shared.elf" "$OUT/reloc-build/prx/relocated_wine_app.prx" \
    || { echo "build_title: the console would refuse this PRX (object past the loaded segment)" >&2; exit 1; }
say "outputs"
sha256sum "$OUT/reloc-build/eboot.bin" "$OUT/reloc-build/prx/relocated_wine_app.prx" | tee "$OUT/outputs.sha256"
