#!/usr/bin/env bash
# Host test of title-jkiv.patch, design 4.3: with logs off (System/settings.ini has no logs=1) the title's
# session ring writes nothing; with logs on it writes Logs/session-N.log. Builds the patched pw_diagnostics.c
# with ps5log on the host.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
BASE="${JK_TITLE_BASE:-$HOME/orbis-win-host-bootstrap/native298-package277}"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
for r in prospero/native/wine64_main.c prospero/native/pw_diagnostics.c orbis/src/native/pw_wow_log_ps4.c; do
    mkdir -p "$T/src/$(dirname "$r")"; cp "$BASE/$r" "$T/src/$r"; done
cp "$BASE/prospero/native/pw_diagnostics.h" "$T/src/prospero/native/"
rm -rf "$T/src/prospero/native/ps5log"; cp -rL "$BASE/prospero/native/ps5log" "$T/src/prospero/native/ps5log"
(cd "$T/src" && patch -s -p1 < "$here/title-jkiv.patch")
cat > "$T/main.c" <<'CEOF'
#include "pw_diagnostics.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static int run(const char *root, const char *settings)
{
    char p[600];
    snprintf(p, sizeof p, "%s/System", root); mkdir(root, 0755); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/System/settings.ini", root);
    if (settings) { FILE *f = fopen(p, "w"); fputs(settings, f); fclose(f); } else unlink(p);
    (void)pw_diagnostics_open(root, "test", "launcher", 1);
    pw_diagnostics_log("hello");
    pw_diagnostics_resume();
    pw_diagnostics_close("test");
    snprintf(p, sizeof p, "%s/Logs/session-0.log", root);
    int there = access(p, F_OK) == 0;
    snprintf(p, sizeof p, "rm -rf '%s/Logs'", root); if (system(p)) {}
    return there;
}
int main(int argc, char **argv)
{
    (void)argc;
    int bad = 0;
    if (run(argv[1], NULL)) { puts("FAIL logs off (no settings.ini) wrote a session log"); bad++; }
    if (run(argv[1], "logs=0\n")) { puts("FAIL logs=0 wrote a session log"); bad++; }
    if (!run(argv[1], "logs=1\n")) { puts("FAIL logs=1 wrote no session log"); bad++; }
    printf("test_diag_gate: 3 checks, %d failed\n", bad);
    return bad != 0;
}
CEOF
N="$T/src/prospero/native"
gcc -std=gnu11 -O1 -w -I"$N" -I"$N/ps5log" "$N/pw_diagnostics.c" "$N/ps5log/ps5log.c" "$T/main.c" -o "$T/t" -lpthread
"$T/t" "$T/root"
