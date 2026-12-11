#!/usr/bin/env bash
# Regenerate title-jkiv.patch: base native298-package277 + the JK4SPEED 1.11 title patch
# (Jk4Speed-export/title/title-jk4speed.patch, JK4_PATCH) + the JKIV edits in make_title_patch.py.
here="$(cd "$(dirname "$0")" && pwd)"
JK4_PATCH="${JK4_PATCH:?set JK4_PATCH to title/title-jk4speed.patch of the Jk4Speed repository}"
set -e
B=~/orbis-win-host-bootstrap/native298-package277
T=$(mktemp -d)
for r in prospero/native/wine64_main.c prospero/native/pw_diagnostics.c orbis/src/native/pw_wow_log_ps4.c prospero/native/ps5log/ps5log.h; do
  mkdir -p $T/a/$(dirname $r) $T/b/$(dirname $r); cp $B/$r $T/a/$r; cp $B/$r $T/b/$r; done
(cd $T/b && patch -p1 -s < "$JK4_PATCH")
python3 -I "$here/make_title_patch.py" $T/b
(cd $T && diff -ru a b > "$here/title-jkiv.patch" || true)
sed -i 's|^diff -ru a/\(.*\) b/.*$||' "$here/title-jkiv.patch"
sed -i -E 's#^(---|\+\+\+) ([ab]/[^\t]*)\t.*#\1 \2#' "$here/title-jkiv.patch"
sed -i '/^$/d' "$here/title-jkiv.patch"
# verify it applies
T2=$(mktemp -d); for r in prospero/native/wine64_main.c prospero/native/pw_diagnostics.c orbis/src/native/pw_wow_log_ps4.c prospero/native/ps5log/ps5log.h; do mkdir -p $T2/$(dirname $r); cp $B/$r $T2/$r; done
(cd $T2 && patch -p1 --dry-run < "$here/title-jkiv.patch")
wc -l "$here/title-jkiv.patch"
rm -rf $T $T2
