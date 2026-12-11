/* jkiv-wine-3 host test of the glue switch (env PW_DECOMMIT_KEEP over file
 * <config_dir>/pw_decommit_keep). keep_switch.inc is the configure block cut
 * from the patched glue by run_keep_tests.sh. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef struct { int dummy; } PwWineDmem;
static PwWineDmem dmem;
static size_t got_cap;
static int calls;
static void pw_wine_dmem_keep_config(PwWineDmem *d, size_t cap, uint64_t age, uint64_t (*now)(void))
{
    (void)d; (void)age; (void)now;
    got_cap = cap;
    calls++;
}
const char *config_dir;
#include "keep_switch.inc"

static void put(const char *text)
{
    char path[512];
    FILE *f;
    snprintf(path, sizeof(path), "%s/pw_decommit_keep", config_dir);
    if (!text) { remove(path); return; }
    f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

static void expect(const char *what, const char *env, const char *file, size_t mib)
{
    if (env) setenv("PW_DECOMMIT_KEEP", env, 1); else unsetenv("PW_DECOMMIT_KEEP");
    put(file);
    calls = 0; got_cap = 0;
    jkiv_decommit_keep_configure();
    if ((mib && (calls != 1 || got_cap != mib << 20)) || (!mib && calls)) {
        fprintf(stderr, "FAIL %s: calls %d cap %zu want %zu MiB\n", what, calls, got_cap >> 20, mib);
        exit(1);
    }
}

int main(int argc, char **argv)
{
    config_dir = argc > 1 ? argv[1] : ".";
    expect("absent", NULL, NULL, 0);
    expect("file 128", NULL, "128", 128);
    expect("file 128 newline", NULL, "128\n", 128);
    expect("file 0", NULL, "0\n", 0);
    expect("file junk", NULL, "12x\n", 0);
    expect("file empty", NULL, "", 0);
    expect("file two lines", NULL, "128\n\n", 0);
    expect("file huge clamps", NULL, "999999", 2048);
    expect("env over file", "64", "128", 64);
    expect("env 0 over file", "0", "128", 0);
    expect("env junk over file", "abc", "128", 0);
    expect("env without file", "32", NULL, 32);
    config_dir = NULL;
    expect("no config_dir", NULL, NULL, 0);
    printf("switch OK (13 cases)\n");
    return 0;
}
