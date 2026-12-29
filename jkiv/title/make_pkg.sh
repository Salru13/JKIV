#!/usr/bin/env bash
# SPDX-License-Identifier: LGPL-2.1-or-later
# Copyright 2026 XxXJoker13XxX and contributors
#
# Package the JKIV title (WSL), after build_title.sh (design rev 6, section 9 + W1-W9):
#
#   /app0/eboot.bin, sce_module/relocated_wine_app.prx   this title (build_title.sh)
#   /app0/sce_module/*, win/**                           runtime slot jkiv-wine-3 (prod): its 15 modules in
#                                                        sce_module/ and win/wine/lib/wine/x86_64-unix/
#                                                        (runtime.lst); every other runtime file from the
#                                                        bench package 282 payload, unchanged
#   /app0/sce_module/libvulkan.prx                       vulkan slot: vk-lift r2 1f3693c2, prod paths (df49c368)
#   /app0/sce_module/dxvknative.prx                      the native DXVK server, clean prod 040b55db (dev hooks compiled out) (switch file System/engine/flags.txt)
#   /app0/sce_sys/                                       JKIV art, param.sfo, keystone from 282
#   /app0/jkiv-files/engines/std-38/                     the engine set (engine.ini + client, vcfast, confs,
#                                                        profile bases), engines.ini default = std-38
#   /app0/jkiv-files/seed/                               the Wine prefix seed (one per game, imported at PLAY)
#   /app0/licenses/                                      licence texts
#
# No game file, no mod file, no Blur part of the bench payload (blur-files/, native287/, seed245/).
#
#   JK_STEP=A jkiv/title/make_pkg.sh   stage + checks + jkiv-files/release.txt, then STOP (prints its path and sha256)
#   JK_STEP=B jkiv/title/make_pkg.sh   after the owner put release.sig (raw 64-byte Ed25519 of release.txt) at
#                                      $JK_RELEASE_SIG (default $OUT/release.sig): verify it with the public key
#                                      (launcher/src/jk_release_key.h) only, pack the PKG; a signature that does not
#                                      verify, or any file changed since step A, stops it. JK_UNSIGNED=1 packs without
#                                      a signature (the launcher then shows "Unofficial build").
# The owner signs release.txt; no script here ever holds or uses the private key.
#
# Inputs (env overrides): JK_MAIN_REPO (the main checkout, read only), JK_RT_DIR (jkiv-wine-3, pinned: runtime.lst +
# ntdll + wineserver; another runtime needs JK_RT_LST_SHA/JK_RT_NTDLL_SHA/JK_RT_WINESERVER_SHA), JK_BUILD (r22, pinned),
# JK_VULKAN_PRX, JK_SERVER_PRX + JK_SERVER_SHA, JK_CLIENT + JK_CLIENT_SHA (the pin; a new file needs its full sha), JK_VCFAST_VC, JK_VCFAST_IV.
# Output: $JK_TITLE_OUT/package/IV0000-JKIV00001_00-JKIV000000000001.pkg
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
jkiv="$(cd "$here/.." && pwd)"
launcher="$jkiv/launcher"
B="${JK_BOOTSTRAP:-$HOME/orbis-win-host-bootstrap}"
OUT="${JK_TITLE_OUT:-$B/jkiv-title-r1}"
UROOT="${JK_BASE_UROOT:-$B/mwbench-package002/base/uroot}"
MAIN="${JK_MAIN_REPO:?set JK_MAIN_REPO to the working repo that holds the engine and runtime outputs}"
RT="${JK_RT_DIR:-$MAIN/.claude/worktrees/dreamy-joliot-48e64e/evidence/runtime/jkiv-wine-3}"
# the runtime this release ships (jkiv-wine-3 v2: decommit keep; A2 present but off by engine.ini): a different set fails
RT_LST_SHA="${JK_RT_LST_SHA:-8fb6b6032833a7fe83a958655f00a29e64d0159dad18631c960123cd60b0049d}"
RT_NTDLL_SHA="${JK_RT_NTDLL_SHA:-015d7de946cd84b6317aec5637b29dc95ad926de80040791c4a7d72c06b26054}"
RT_WINESERVER_SHA="${JK_RT_WINESERVER_SHA:-447980187fa0b1e4230d23c625e4261c494b88cab499deeb6b8b9bfac988be03}"
# the build name the title must carry (build_title.sh JK_BUILD): a title built for another round fails
BUILD_WANT="JKIV 1.01${JK_BUILD:+ $JK_BUILD}"
[ "${JK_BUILD:-}" = "${JK_BUILD_PIN:-r22}" ] || die_early=1
VULKAN="${JK_VULKAN_PRX:-$MAIN/.claude/worktrees/dreamy-joliot-48e64e/evidence/runtime/vulkan/libvulkan-s36pgo-r2-1f3693c2-prod.prx}"
SERVER="${JK_SERVER_PRX:-$MAIN/evidence/engine/jkiv-prod/dxvknative-r21-99c920bc.prx}"
CLIENT="${JK_CLIENT:-$MAIN/evidence/clients/d3d9-r21-d301627a.dll}"
# VC: the r21 release asi. GTA IV: r22 = r21 + the radio list fix (saves stopped after a radio station past the 20th had played)
VCFAST_VC="${JK_VCFAST_VC:-$MAIN/evidence/vcfast/vcfast-r21-vc-4a498a9d.asi}"
VCFAST_IV="${JK_VCFAST_IV:-$MAIN/evidence/vcfast/vcfast-r22-iv-7f5daee1.asi}"
# r17: Ultimate ASI Loader (ThirteenAG, MIT) as xlive.dll, put into a GTA IV 1.0.8.0 folder without a loader
ASI_LOADER="${JK_ASI_LOADER:-$MAIN/evidence/vcange/plugins-x/xlive.dll}"
# r17 (owner 2026-12-18): XLivelessAddon (ThirteenAG, no licence text published; shipped by the owner's decision) + the
# stock VCANGE 7.0.1 ini, put into plugins/ of a GTA IV 1.0.8.0 folder that has none (UAL alone does not start 1.0.8.0)
XLIVELESS="${JK_XLIVELESS:-$MAIN/evidence/vcange/plugins-x/XLivelessAddon.asi}"
XLIVELESS_INI="${JK_XLIVELESS_INI:-$MAIN/evidence/vcange/pack-top/XLivelessAddon.ini}"
SEED_PREFIX="${JK_SEED_PREFIX:-$B/jk4speed-title-r4/seed-src}"   # a clean Wine prefix (user prospero), only read
ENGINE_SET=std-38
TITLE_ID="${TITLE_ID:-JKIV00001}"
CONTENT_ID="IV0000-${TITLE_ID}_00-JKIV000000000001"
TOOLS="$B/native298-package277/orbis/sdk/orbis-sdk-v1/sdk/bin/linux"
PKGTOOL="$TOOLS/PkgTool.Core"
export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1
export LD_LIBRARY_PATH="${JK_OPENSSL11_LIB:-$HOME/.cache/orbis-ports/openssl11/lib}${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

say() { printf '== %s\n' "$*"; }
die() { echo "make_pkg: $*" >&2; exit 1; }
[ -z "${die_early:-}" ] || die "JK_BUILD is '${JK_BUILD:-}', this release is ${JK_BUILD_PIN:-r22} (set JK_BUILD_PIN for another round)"
STEP="${JK_STEP:-}"
[ "$STEP" = A ] || [ "$STEP" = B ] || die "set JK_STEP=A (stage + release.txt, then stop for the owner's signature) or JK_STEP=B (verify release.sig + pack)"
[ -f "$OUT/reloc-build/eboot.bin" ] || die "run build_title.sh first"
[ -x "$PKGTOOL" ] || die "missing $PKGTOOL"
# pinned inputs: name, file, sha256 prefix (the full sha is printed and recorded in $OUT/inputs.sha256)
pin() {
    local name=$1 file=$2 want=$3 got
    [ -f "$file" ] || die "missing $name: $file"
    got=$(sha256sum "$file" | cut -d' ' -f1)
    [ "${got:0:${#want}}" = "$want" ] || die "$name is ${got:0:16}, want $want"
    printf '   %s %s\n' "${got:0:16}" "$name"
    printf '%s  %s\n' "$got" "$name" >> "$OUT/inputs.sha256"
}

STAGE="$OUT/pkg-stage"
LIST="$OUT/files.tsv"
REL="$STAGE/jkiv-files/release.txt"
STATE_A="$OUT/release-step-a.txt"
PKH="$launcher/src/jk_release_key.h"
# the launcher's own release check (jk_release_verify), host build
RCHECK="$OUT/release_check"
build_release_check() {
    cc -std=c11 -D_DEFAULT_SOURCE -O2 -Wall -Wextra -Werror -I"$launcher/src" -o "$RCHECK" "$here/release_check.c" \
        "$launcher/src/jk_release.c" "$launcher/src/jk_ed25519.c" "$launcher/src/jk_fs.c" "$launcher/src/jk_sha256.c" \
        || die "release_check does not build"
}
# a tree of links that mirrors the package from the list (<rel> -> its source), where release_check runs
mirror() {
    rm -rf "$OUT/release-mirror"
    python3 -I - "$LIST" "$OUT/release-mirror" <<'PYEOF'
import os, sys
lst, root = sys.argv[1], sys.argv[2]
for line in open(lst, encoding="utf-8"):
    rel, src = line.rstrip("\n").split("\t", 1)
    dst = os.path.join(root, rel)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    os.symlink(os.path.abspath(src), dst)
PYEOF
}
# openssl Ed25519 verify of file $1 with signature $2 and the 32-byte public key given as 64 hex digits $3
ed_verify() {
    local pem="$OUT/release-pub.pem"
    { echo "-----BEGIN PUBLIC KEY-----"; printf '%s' "302a300506032b6570032100$3" | xxd -r -p | base64 -w0; echo; echo "-----END PUBLIC KEY-----"; } > "$pem"
    env -u LD_LIBRARY_PATH openssl pkeyutl -verify -pubin -inkey "$pem" -rawin -in "$1" -sigfile "$2" >/dev/null 2>&1
}
PK_HEX=$(grep -o '0x[0-9a-fA-F][0-9a-fA-F]' "$PKH" | sed 's/0x//' | tr -d '\n')
[ ${#PK_HEX} = 64 ] || die "no 32-byte public key in $PKH"

if [ "$STEP" = A ]; then
: > "$OUT/inputs.sha256"

say "pinned inputs"
pin client "$CLIENT" "${JK_CLIENT_SHA:-d301627a977a63a84e28069919df05e61ec7d9af200cab6ebf5c4153e6cc251d}"
pin vcfast.vc "$VCFAST_VC" 4a498a9d8535b1f4437f7ad5bbb544dd95dfbeabf0f18c83d9b3d54af44a00d7
pin vcfast.iv "$VCFAST_IV" 7f5daee141ab0e9415b252d907e0c3f38b9014188327da98beae1e643804bf27
pin asi_loader "$ASI_LOADER" f8a9852c0a26e356b095661f6b85079f6f95098558f5c3453d9a96fc8cceb28e
pin xliveless "$XLIVELESS" 97a750dad9129fbd37233bdf0e5f574098f90776ebb00c68214d2f87084f891d
pin xliveless_ini "$XLIVELESS_INI" f4bf6e406b551dc8970fe9b54460eb1f1edb3d77727b8246ecf953d37e0085c4
pin server "$SERVER" "${JK_SERVER_SHA:-99c920bc2422cfa48ccc2c564635afcd58292603e925fffa961c98b4357bf9a8}"
pin vulkan "$VULKAN" df49c368
pin runtime.lst "$RT/runtime.lst" "$RT_LST_SHA"
pin runtime.ntdll "$RT/sce_module/ntdll.prx" "$RT_NTDLL_SHA"
pin runtime.wineserver "$RT/sce_module/wineserver.prx" "$RT_WINESERVER_SHA"
grep -q "^sce_module/ntdll.prx $RT_NTDLL_SHA\$" "$RT/runtime.lst" && grep -q "^win/wine/lib/wine/x86_64-unix/ntdll.prx $RT_NTDLL_SHA\$" "$RT/runtime.lst" \
    || die "runtime.lst does not list ntdll ${RT_NTDLL_SHA:0:8} in both places"
grep -q "^sce_module/wineserver.prx $RT_WINESERVER_SHA\$" "$RT/runtime.lst" || die "runtime.lst does not list wineserver ${RT_WINESERVER_SHA:0:8}"
grep -a -q "$BUILD_WANT" "$OUT/reloc-build/prx/relocated_wine_app.prx" || die "the title is not '$BUILD_WANT': run JK_BUILD=${JK_BUILD:-} build_title.sh"
# every pin passed: only now the old stage and package go (a refused build leaves the last package in place)
rm -rf "$STAGE" "$OUT/package" "$OUT/seed" "$OUT/engine-src"
mkdir -p "$STAGE/jkiv-files/engines" "$STAGE/sce_module" "$STAGE/sce_sys" "$STAGE/licenses" "$OUT/package"
pin eboot.bin "$OUT/reloc-build/eboot.bin" ""
pin relocated_wine_app.prx "$OUT/reloc-build/prx/relocated_wine_app.prx" ""

say "engine set $ENGINE_SET"
python3 -I "$jkiv/engines/make_engine_set.py" "$jkiv/engines/$ENGINE_SET" "$STAGE/jkiv-files/engines/$ENGINE_SET" \
    d3d9.dll="$CLIENT" vcfast-vc.asi="$VCFAST_VC" vcfast-iv.asi="$VCFAST_IV" xlive.dll="$ASI_LOADER" \
    XLivelessAddon.asi="$XLIVELESS" XLivelessAddon.ini="$XLIVELESS_INI"
printf '[engines]\ndefault = %s\n' "$ENGINE_SET" > "$STAGE/jkiv-files/engines/engines.ini"
rm -f "$STAGE/jkiv-files/engines/$ENGINE_SET/engine.ini.in"
mkdir -p "$STAGE/jkiv-files/about"
cp "$launcher/assets/CREDITS.txt" "$STAGE/jkiv-files/about/CREDITS.txt"

say "runtime slot $(sed -n "s/^id = //p" "$RT/runtime.ini" | head -1) (prod) + vulkan slot + server"
: > "$LIST"
printf 'eboot.bin\t%s\n' "$OUT/reloc-build/eboot.bin" >> "$LIST"
printf 'sce_module/relocated_wine_app.prx\t%s\n' "$OUT/reloc-build/prx/relocated_wine_app.prx" >> "$LIST"
declare -A REPL=()
while read -r rel sha; do
    [ -n "$rel" ] || continue
    src="$RT/sce_module/$(basename "$rel")"
    got=$(sha256sum "$src" | cut -d' ' -f1)
    [ "$got" = "$sha" ] || die "runtime $rel is ${got:0:16}, runtime.lst has ${sha:0:16}"
    REPL[$rel]=$src
done < "$RT/runtime.lst"
REPL[sce_module/libvulkan.prx]=$VULKAN
# the 282 payload also carries a dev libvulkan in Wine's unix lib folder (it reads the shared dev folder): both
# copies are the prod vulkan slot, so whichever one is loaded is the prod file
[ ! -e "$UROOT/win/wine/lib/wine/x86_64-unix/libvulkan.prx" ] || REPL[win/wine/lib/wine/x86_64-unix/libvulkan.prx]=$VULKAN
REPL[sce_module/dxvknative.prx]=$SERVER
[ ! -e "$UROOT/sce_module/dxvknative.prx" ] || die "the 282 payload has its own dxvknative.prx: decide which one ships"
for f in "$UROOT"/sce_module/*; do
    n=sce_module/$(basename "$f")
    [ "$n" = sce_module/relocated_wine_app.prx ] && continue
    [ -n "${REPL[$n]:-}" ] || printf '%s\t%s\n' "$n" "$f" >> "$LIST"
done
(cd "$UROOT" && find win -type f | sort) | while read -r rel; do
    [ -n "${REPL[$rel]:-}" ] || printf '%s\t%s\n' "$rel" "$UROOT/$rel"
done >> "$LIST"
for rel in "${!REPL[@]}"; do printf '%s\t%s\n' "$rel" "${REPL[$rel]}"; done | sort >> "$LIST"
echo "   replaced: ${#REPL[@]} files (runtime 30 + libvulkan + dxvknative)"

say "scrub the build host's home path (equal length; no personal data in the package)"
FSELF="${JK_FSELF_STRSWAP:-$MAIN/tools/jkiv_rt/fself_strswap.py}"
[ -f "$FSELF" ] || die "missing $FSELF"
BUSER=$(id -un)
rm -rf "$OUT/scrub"
python3 -I "$here/scrub_paths.py" list "$LIST" "$OUT/scrub" "$FSELF" | tail -6

say "Wine prefix seed (jkiv-files/seed)"
[ -f "$SEED_PREFIX/user.reg" ] || die "missing the seed prefix $SEED_PREFIX"
# the seed's app: entries must resolve to the files this package ships at those paths
APPROOT="$OUT/seed-approot"
rm -rf "$APPROOT"; mkdir -p "$APPROOT"
while IFS=$'\t' read -r rel src; do
    case "$rel" in win/*) mkdir -p "$APPROOT/$(dirname "$rel")"; ln -s "$src" "$APPROOT/$rel" ;; esac
done < "$LIST"
SEED_SRC="$OUT/seed-src-scrub"
rm -rf "$SEED_SRC" "$OUT/neutral"; cp -al "$SEED_PREFIX" "$SEED_SRC"
python3 -I "$here/scrub_paths.py" tree "$SEED_SRC" "$FSELF" | tail -4
python3 -I "$here/neutral_words.py" tree "$SEED_SRC" "$FSELF" | tail -6
python3 -I "$launcher/tools/make_seed.py" "$SEED_SRC" "$OUT/seed" --app-root "$APPROOT" --saves keep | tee "$OUT/seed.txt"
cp -a "$OUT/seed" "$STAGE/jkiv-files/seed"
got=$(sha256sum "$OUT/seed/index.txt" | cut -d' ' -f1)
printf '   %s seed/index.txt (%s objects)\n' "${got:0:16}" "$(ls "$STAGE/jkiv-files/seed/objects" | wc -l)"
printf '%s  seed/index.txt\n' "$got" >> "$OUT/inputs.sha256"

say "FusionFix (owner: shipped in the PKG; design 7)"
# JK_FUSIONFIX_DIR/<gtaiv|vc>/ = the pinned FusionFix files with their game-folder paths (plugins/..., update/...);
# JK_FUSIONFIX_DIR/FusionFix-*.txt (licence, source note) ship in licenses/. files.txt = "<sha256> <path>" per file.
FF="${JK_FUSIONFIX_DIR:-$HOME/jkiv-work/fusionfix}"
for g in gtaiv vc; do
    [ -d "$FF/$g" ] && [ -n "$(find "$FF/$g" -type f | head -1)" ] || die "missing FusionFix files for $g in $FF/$g (owner: FusionFix ships in the PKG)"
    ls "$FF/$g" | grep -qi '^plugins$' || die "FusionFix $g: no plugins/ folder in $FF/$g"
    find "$FF/$g" -type f -iname 'GTAIV.EFLC.FusionFix.asi' | grep -q . || die "FusionFix $g: no GTAIV.EFLC.FusionFix.asi"
    mkdir -p "$STAGE/jkiv-files/fusionfix/$g"
    (cd "$FF/$g" && find . -type f | sed 's#^\./##' | LC_ALL=C sort) | while read -r rel; do
        mkdir -p "$STAGE/jkiv-files/fusionfix/$g/$(dirname "$rel")"
        cp "$FF/$g/$rel" "$STAGE/jkiv-files/fusionfix/$g/$rel"
        printf '%s %s\n' "$(sha256sum "$FF/$g/$rel" | cut -d' ' -f1)" "$rel"
    done > "$STAGE/jkiv-files/fusionfix/$g/files.txt"
    printf '%s  fusionfix/%s/files.txt (%s files)\n' "$(sha256sum "$STAGE/jkiv-files/fusionfix/$g/files.txt" | cut -d' ' -f1)" "$g" \
        "$(wc -l < "$STAGE/jkiv-files/fusionfix/$g/files.txt")" | tee -a "$OUT/inputs.sha256" | sed 's/^/   /'
done
# the licence (GPL-3.0) and the corresponding-source note ship as licenses/FusionFix-*.txt
ls "$FF"/FusionFix-*.txt >/dev/null 2>&1 || die "missing the FusionFix licence texts (FusionFix-*.txt) in $FF"
grep -qi "GNU GENERAL PUBLIC LICENSE" "$FF"/FusionFix-*.txt || die "the FusionFix licence text is not in $FF"
mkdir -p "$STAGE/licenses"; cp "$FF"/FusionFix-*.txt "$STAGE/licenses/"
[ -f "$FF/files.txt" ] && cp "$FF/files.txt" "$STAGE/licenses/FusionFix-files.txt"

say "config gate (what a player gets = what was measured)"
# the launcher's own code presses PLAY on fresh game folders with the staged engine set and FusionFix; every ini, profile
# and environment value is compared with the measured setup. A difference that is not on the gate's short list: no package
python3 -I "$jkiv/tools/config_gate.py" --files "$STAGE/jkiv-files" --evidence "$MAIN/evidence/vcange" | sed 's/^/   /' \
    || die "a player would not get the measured setup (see above)"

say "warm caches (owner r11: every player starts warm)"
# JK_CACHE_DIR/{gtaiv,vc}/*.dxvk-cache and JK_CACHE_DIR/radv/<tree>, harvested from JKIV runs with the shipped server
# and libvulkan (same keys). The launcher copies them in at PLAY (missing or smaller DXVK cache; missing RADV files).
CACHE="${JK_CACHE_DIR:-$HOME/jkiv-work/cache}"
for g in gtaiv vc; do
    ls "$CACHE/$g"/*.dxvk-cache >/dev/null 2>&1 || die "missing the warm DXVK cache for $g in $CACHE/$g (owner: caches ship in the PKG)"
done
# RADV tree optional (r11: the console's Mesa cache dirs are 0700, not fetchable): shipped only when not empty
RADV_DIRS=""
if [ -d "$CACHE/radv" ] && [ -n "$(find "$CACHE/radv" -type f | head -1)" ]; then RADV_DIRS=radv; else say "no RADV cache tree in $CACHE/radv: not shipped"; fi
mkdir -p "$STAGE/jkiv-files/cache"
for d in gtaiv vc $RADV_DIRS; do cp -r "$CACHE/$d" "$STAGE/jkiv-files/cache/$d"; done
find "$STAGE/jkiv-files/cache" -type l | grep -q . && die "a link in the cache tree"
(cd "$STAGE/jkiv-files/cache" && find . -type f | sed 's#^\./##' | LC_ALL=C sort | while read -r rel; do
    printf '%s  cache/%s\n' "$(sha256sum "$rel" | cut -d' ' -f1)" "$rel"; done) >> "$OUT/inputs.sha256"
printf '   %s dxvk caches, %s radv files, %s\n' "$(ls "$STAGE"/jkiv-files/cache/{gtaiv,vc}/*.dxvk-cache | wc -l)" \
    "$(find "$STAGE/jkiv-files/cache" -path '*/radv/*' -type f | wc -l)" "$(du -sh "$STAGE/jkiv-files/cache" | cut -f1)"
ls -l "$STAGE"/jkiv-files/cache/{gtaiv,vc}/*.dxvk-cache | awk '{print "   " $5, $NF}' | sed "s#$STAGE/##"

say "sce_sys"
bash "$launcher/tests/run.sh" make_sce_sys >/dev/null
cp "$launcher/build/sce_sys/icon0.png" "$launcher/build/sce_sys/pic1.png" "$STAGE/sce_sys/"
cp "$UROOT/sce_sys/keystone" "$STAGE/sce_sys/keystone"
SFO="$STAGE/sce_sys/param.sfo"
"$PKGTOOL" sfo_new "$SFO" >/dev/null
set_sfo() { "$PKGTOOL" sfo_setentry --value "$3" --type "$2" ${4:+--maxsize "$4"} "$SFO" "$1" >/dev/null; }
set_sfo APP_TYPE integer 1
# the console itself keeps 01.00 (installs over the older ones, as before); JKIV shows 1.01
set_sfo APP_VER utf8 "${JK_APP_VER:-01.00}" 8
set_sfo ATTRIBUTE integer 0x00010000
set_sfo CATEGORY utf8 gd 4
set_sfo CONTENT_ID utf8 "$CONTENT_ID" 48
set_sfo DOWNLOAD_DATA_SIZE integer 0
set_sfo PARENTAL_LEVEL integer 5
set_sfo PUBTOOLINFO utf8 "c_date=20261210,img0_l0_size=0,img0_l1_size=0,img0_sc_ksize=512,img0_pc_ksize=832" 512
set_sfo PUBTOOLVER integer 0x02890000
set_sfo SYSTEM_VER integer 0
set_sfo TITLE utf8 JKIV 128
set_sfo TITLE_ID utf8 "$TITLE_ID" 12
set_sfo VERSION utf8 "${JK_APP_VER:-01.00}" 8
"$PKGTOOL" sfo_listentries "$SFO" > "$OUT/param-sfo.txt"
grep -E 'TITLE|CONTENT_ID|VERSION' "$OUT/param-sfo.txt" | sed 's/^/   /'

say "licences"
cp "$launcher/assets/font/LICENCE.txt" "$STAGE/licenses/UbuntuFont-LICENCE.txt"
cp "$here"/licenses/*.txt "$STAGE/licenses/"
# every licence the package needs (checklist B-7) and the player README: missing = no package
for f in Wine-LGPL-2.1.txt DXVK-zlib.txt Mesa-MIT.txt Runtime-SOURCE.txt FusionFix-GPL-3.0.txt FusionFix-SOURCE.txt \
         UbuntuFont-LICENCE.txt Decoders-NOTICE.txt UltimateASILoader-MIT.txt; do
    [ -s "$STAGE/licenses/$f" ] || die "missing licence text licenses/$f"
done
grep -q "GNU LESSER GENERAL PUBLIC LICENSE" "$STAGE/licenses/Wine-LGPL-2.1.txt" || die "Wine-LGPL-2.1.txt is not the LGPL text"
mkdir -p "$STAGE/docs"
cp "$here/../../docs/launcher/JKIV-README-player.md" "$STAGE/docs/README.md" \
    || die "missing the player README (docs/launcher/JKIV-README-player.md)"
[ -s "$STAGE/docs/README.md" ] || die "the player README is empty"

(cd "$STAGE" && find . -type f | sed 's#^\./##' | sort) | while read -r rel; do printf '%s\t%s\n' "$rel" "$STAGE/$rel"; done >> "$LIST"
# no game file: only our engine set may carry .asi/.dll outside win/ and sce_module/
cut -f1 "$LIST" | grep -v -E '^win/|^sce_module/|^eboot\.bin$' | grep -i -E '\.(exe|rpf|img|wtd|asi|dll)$' \
    | grep -v -E '^jkiv-files/fusionfix/(gtaiv|vc)/' \
    | grep -v -x -E "jkiv-files/engines/$ENGINE_SET/(d3d9\.dll|xlive\.dll|XLivelessAddon\.asi|vcfast-(vc|iv)\.asi)" && die "a game or mod file is in the list" || true
[ "$(cut -f1 "$LIST" | sort | uniq -d | wc -l)" = 0 ] || die "a path is listed twice: $(cut -f1 "$LIST" | sort | uniq -d | head -3)"

# owner (clean prod PKG): no other-project or build-host word (blur, jk4speed, jkflow, nfsmw, prospero, codex_scratch,
# /home/) in any shipped byte or path. The runtime gets an equal-length neutral rename, the same in every file; then
# the hard stop, with no allowlist: only the two unmodified FusionFix files and exact generic third-party tokens
say "neutral words"
python3 -I "$here/neutral_words.py" list "$LIST" "$OUT/neutral" "$FSELF" | tail -4
[ "$(cut -f1 "$LIST" | sort | uniq -d | wc -l)" = 0 ] || die "a path is listed twice after the rename"
python3 -I "$here/neutral_words.py" check "$LIST" > "$OUT/word-check.txt" || { tail -20 "$OUT/word-check.txt"; die "a shipped file holds a forbidden word"; }
tail -1 "$OUT/word-check.txt"
python3 -I "$here/scrub_paths.py" check "$LIST" | tail -5 || die "a shipped file holds a home path"
# no personal data: the build user's name (and JK_DENY_WORDS, space separated) in no shipped byte, ASCII or UTF-16LE
python3 -I - "$LIST" "$BUSER" ${JK_DENY_WORDS:-} <<'PYEOF' || die "a shipped file holds the build user's name"
import sys
lst, words = sys.argv[1], [w.lower() for w in sys.argv[2:] if w]
bad = 0
for line in open(lst, encoding="utf-8"):
    rel, src = line.rstrip(chr(10)).split(chr(9), 1)
    data = open(src, "rb").read().lower()
    for w in words:
        if w.encode() in data or w.encode("utf-16-le") in data or w in rel.lower():
            print(f"   personal word '{w}' in {rel}"); bad += 1
print(f"   personal-word check: {bad} hits")
sys.exit(1 if bad else 0)
PYEOF

say "release record (jkiv-files/release.txt; release.sig only from the owner)"
# The signature covers our code too, not only jkiv-files/: the title (eboot.bin + prx), the native server, the runtime's
# ntdll + wineserver and libvulkan at every installed path (jk_release_verify hashes <app_root>/<path>). Each sha is of
# the file as shipped (after the scrub and the neutral rename).
python3 -I - "$LIST" "$REL" "$BUILD_WANT" <<'PYEOF'
import hashlib, sys
lst, out, build = sys.argv[1], sys.argv[2], sys.argv[3]
src = {}
for line in open(lst, encoding="utf-8"):
    rel, path = line.rstrip("\n").split("\t", 1)
    src[rel] = path
U = "win/wine/lib/wine/x86_64-unix/"
need = ["eboot.bin", "sce_module/relocated_wine_app.prx", "sce_module/dxvknative.prx", "sce_module/ntdll.prx", U + "ntdll.prx",
        "sce_module/wineserver.prx", U + "wineserver.prx", "sce_module/libvulkan.prx"]
maybe = [U + "dxvknative.prx", U + "libvulkan.prx"]
miss = [r for r in need if r not in src]
if miss:
    sys.exit("release record: not in the list: " + ", ".join(miss))
rels = need + [r for r in maybe if r in src]
rels += sorted(r for r in src if r.startswith("jkiv-files/") and r not in ("jkiv-files/release.txt", "jkiv-files/release.sig"))
lines = ["JKIV-RELEASE 1", "build " + build]
for r in rels:
    lines.append("%s  %s" % (hashlib.sha256(open(src[r], "rb").read()).hexdigest(), r))
open(out, "w", newline="\n").write("\n".join(lines) + "\n")
print("   release.txt: %d files (title, server, ntdll, wineserver, libvulkan + every file under jkiv-files/)" % (len(lines) - 2))
PYEOF
[ -s "$REL" ] || die "no release.txt"
printf 'jkiv-files/release.txt\t%s\n' "$REL" >> "$LIST"
# the record is shipped: the same word, home-path and personal-word checks as every file
printf 'jkiv-files/release.txt\t%s\n' "$REL" > "$OUT/release-list.tsv"
python3 -I "$here/neutral_words.py" check "$OUT/release-list.tsv" | tail -1 || die "release.txt holds a forbidden word"
python3 -I "$here/scrub_paths.py" check "$OUT/release-list.tsv" | tail -1 || die "release.txt holds a home path"
for w in "$BUSER" ${JK_DENY_WORDS:-}; do if grep -a -i -q -- "$w" "$REL"; then die "release.txt holds a personal word"; fi; done
# rehearsal: the launcher's own check on a mirror of the package, signed with the RFC 8032 test key (never the
# release key): the list parses and every file is at its hash; the openssl verify of step B accepts that signature
build_release_check
mirror
"$RCHECK" "$OUT/release-mirror" --rehearse | sed 's/^/   /' || die "the launcher's release check fails on this package (test key)"
ed_verify "$REL" "$OUT/release-mirror/jkiv-files/release.sig" d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a \
    || die "openssl does not verify the test signature: step B could not verify the owner's"
! ed_verify "$REL" "$OUT/release-mirror/jkiv-files/release.sig" "$PK_HEX" || die "the test key verifies as the release key"
rm -rf "$OUT/release-mirror"
REL_SHA=$(sha256sum "$REL" | cut -d' ' -f1)
printf 'release_sha=%s\nlist_sha=%s\nbuild=%s\n' "$REL_SHA" "$(sha256sum "$LIST" | cut -d' ' -f1)" "$BUILD_WANT" > "$STATE_A"
say "step A done: sign this file, then run JK_STEP=B"
echo "   release.txt: $REL"
echo "   sha256:      $REL_SHA"
echo "   bytes:       $(stat -c %s "$REL"), lines: $(wc -l < "$REL")"
echo "   signature:   raw 64-byte Ed25519 of release.txt -> ${JK_RELEASE_SIG:-$OUT/release.sig}"
exit 0
fi

# ---- step B: the owner's signature, then the package ------------------------------------------------------------
[ -f "$STATE_A" ] && [ -f "$REL" ] && [ -f "$LIST" ] || die "run JK_STEP=A first"
want_rel=$(sed -n 's/^release_sha=//p' "$STATE_A"); want_list=$(sed -n 's/^list_sha=//p' "$STATE_A")
[ "$(sed -n 's/^build=//p' "$STATE_A")" = "$BUILD_WANT" ] || die "step A was for '$(sed -n 's/^build=//p' "$STATE_A")', this is '$BUILD_WANT'"
[ "$(sha256sum "$REL" | cut -d' ' -f1)" = "$want_rel" ] || die "release.txt changed since step A"
[ "$(sha256sum "$LIST" | cut -d' ' -f1)" = "$want_list" ] || die "the file list changed since step A"
SIG="${JK_RELEASE_SIG:-$OUT/release.sig}"
say "release signature"
echo "   release.txt ${want_rel:0:16}"
rm -f "$STAGE/jkiv-files/release.sig"
build_release_check
if [ -f "$SIG" ]; then
    [ "$(stat -c %s "$SIG")" = 64 ] || die "$SIG is not a raw 64-byte Ed25519 signature"
    ed_verify "$REL" "$SIG" "$PK_HEX" || die "release.sig does not verify against jk_release_key.h for this release.txt: not packaged"
    cp "$SIG" "$STAGE/jkiv-files/release.sig"
    printf 'jkiv-files/release.sig\t%s\n' "$STAGE/jkiv-files/release.sig" >> "$LIST"
    # the launcher's own check, real key, on a mirror of the package: every file still at its signed hash
    mirror
    "$RCHECK" "$OUT/release-mirror" | sed 's/^/   /' || die "the launcher would not show OFFICIAL for this package"
    rm -rf "$OUT/release-mirror"
    echo "   release.sig $(sha256sum "$SIG" | cut -c1-16) verified: Official Build"
elif [ "${JK_UNSIGNED:-0}" = 1 ]; then
    echo "   no release.sig (JK_UNSIGNED=1): Unofficial build"
else
    die "no release.sig at $SIG: the owner signs $REL first (JK_UNSIGNED=1 packs an Unofficial build)"
fi
rm -rf "$OUT/package"; mkdir -p "$OUT/package"

say "gp4 + pkg"
python3 -I "$here/make_gp4.py" "$OUT/jkiv.gp4" "$CONTENT_ID" "$LIST"
"$PKGTOOL" pkg_build "$OUT/jkiv.gp4" "$OUT/package" > "$OUT/pkg-build.log" 2>&1 || { tail -20 "$OUT/pkg-build.log"; die "pkg_build failed"; }
PKG="$OUT/package/$CONTENT_ID.pkg"
[ -f "$PKG" ] || die "no package written"
"$PKGTOOL" pkg_validate "$PKG" > "$OUT/pkg-validate.log" 2>&1 || { tail -20 "$OUT/pkg-validate.log"; die "pkg_validate failed"; }
grep -c '\[OK\]' "$OUT/pkg-validate.log" | sed 's/^/   validate OK lines: /'
if grep -q '\[FAIL\]\|\[ERROR\]' "$OUT/pkg-validate.log"; then die "pkg_validate reported a failure"; fi

say "package"
sha256sum "$PKG" | tee "$OUT/package.sha256"
stat -c '%s bytes' "$PKG"
