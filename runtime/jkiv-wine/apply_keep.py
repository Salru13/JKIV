#!/usr/bin/env python3
"""jkiv-wine-3: apply the decommit hysteresis (PW_DECOMMIT_KEEP) to
pw_wine_dmem.c / pw_wine_dmem.h (prospero-win-108194e/wine/ps5) and the
ntdll dmem glue (pw_wine_dmem_glue_ps4.c).

usage: apply_keep.py DMEM_C DMEM_H GLUE_C OUTDIR
Writes OUTDIR/{pw_wine_dmem.c,pw_wine_dmem.h,pw_wine_dmem_glue_ps4.c}.
Every edit is anchored on text that must occur exactly once.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def sub(text, old, new, what):
    n = text.count(old)
    if n != 1:
        sys.exit(f'apply_keep: anchor "{what}" found {n} times')
    return text.replace(old, new)


def main():
    dmem_c, dmem_h, glue_c, out = sys.argv[1:5]
    inc = open(os.path.join(HERE, 'pw_dmem_keep.inc')).read()
    h = open(dmem_h).read()
    c = open(dmem_c).read()
    g = open(glue_c).read()

    h = sub(h, '\n#endif', '''
/* jkiv-wine-3 decommit hysteresis (off unless configured). */
typedef struct PwWineDmemKeepStats {
    uint64_t kept, kept_bytes, reuses, reused_bytes, evictions, expiries, given_back_bytes;
    uint64_t peak_total, total;
    uint32_t entries;
} PwWineDmemKeepStats;
/* Decommit: like pw_wine_dmem_replace(protection 0), but with keep on a
 * range of >= 64 KiB inside one run keeps its direct memory mapped with
 * no access for a later commit. 0, or -1 with the range reserved. */
int pw_wine_dmem_decommit(PwWineDmem *, uintptr_t address, size_t bytes);
/* cap_bytes 0 turns keep off (and gives everything kept back). max_age is
 * in now() units. One PwWineDmem at a time. */
void pw_wine_dmem_keep_config(PwWineDmem *, size_t cap_bytes, uint64_t max_age, uint64_t (*now)(void));
void pw_wine_dmem_keep_stats(PwWineDmem *, PwWineDmemKeepStats *);

#endif''', 'header end')

    c = sub(c, '\nint pw_wine_dmem_init(', '\n' + inc + '\nint pw_wine_dmem_init(', 'init')
    c = sub(c, '''    protection &= 7;
    lock(d);
    if (!valid(d, address, bytes) ||
        d->run_count + replace_needs(d, address, bytes, protection) > d->run_capacity ||''', '''    protection &= 7;
    lock(d);
    if (keep_on(d)) {
        keep_expire(d);
        if (protection && valid(d, address, bytes) && d->run_count + 1 <= d->run_capacity &&
            !keep_take(d, address, bytes, protection)) {
            unlock(d);
            return 0;
        }
        keep_cut(d, address, address + bytes, 1);
    }
    if (!valid(d, address, bytes) ||
        d->run_count + replace_needs(d, address, bytes, protection) > d->run_capacity ||''', 'replace')
    c = sub(c, '''    lock(d);
    if (!valid(d, address, bytes) ||
        d->run_count + replace_needs(d, address, bytes, 1) > d->run_capacity) {''', '''    lock(d);
    if (keep_on(d)) {
        /* The caller's mapping is already over the range: release only. */
        keep_expire(d);
        keep_cut(d, address, address + bytes, 0);
    }
    if (!valid(d, address, bytes) ||
        d->run_count + replace_needs(d, address, bytes, 1) > d->run_capacity) {''', 'adopt')
    c = sub(c, '''    protection &= 7;
    lock(d);
    if (!valid(d, address, bytes)) goto failed;''', '''    protection &= 7;
    lock(d);
    if (keep_on(d)) keep_expire(d);
    if (!valid(d, address, bytes)) goto failed;''', 'protect')
    c = sub(c, '                if (back(d, at, to - at, protection)) goto counted;',
            '                if (keep_on(d) ? keep_fill(d, at, to, protection)\n'
            '                               : back(d, at, to - at, protection)) goto counted;', 'protect gap')

    g = sub(g, '            status |= pw_wine_dmem_replace(&dmem, at, piece, (unsigned)protection & 7);',
            '            status |= ((unsigned)protection & 7)\n'
            '                ? pw_wine_dmem_replace(&dmem, at, piece, (unsigned)protection & 7)\n'
            '                : pw_wine_dmem_decommit(&dmem, at, piece);', 'glue mmap')
    g = sub(g, '        if (state > 0) heap_use_direct_memory();',
            '        if (state > 0) heap_use_direct_memory();\n'
            '        if (state > 0) jkiv_decommit_keep_configure();', 'glue region')
    g = sub(g, '\nvoid __wine_ps5_dmem_region(void *base, size_t size)\n', '''
/* jkiv-wine-3: decommit keep cap in MiB from env PW_DECOMMIT_KEEP, else
 * from the file <config_dir>/pw_decommit_keep (decimal MiB, optional
 * newline); absent or invalid = off. PW_DECOMMIT_KEEP_MS (default 2000). */
extern const char *config_dir;   /* ntdll loader.c, set by init_paths() before virtual_init() */
static uint64_t jkiv_keep_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}
static unsigned long jkiv_keep_parse(const char *text)
{
    unsigned long value = 0;
    int digits = 0;

    for (; *text >= '0' && *text <= '9' && digits < 6; text++, digits++)
        value = value * 10 + (unsigned long)(*text - '0');
    if (!digits || (*text && strcmp(text, "\\n"))) return 0;
    return value;
}
static void jkiv_decommit_keep_configure(void)
{
    const char *mib = getenv("PW_DECOMMIT_KEEP"), *ms = getenv("PW_DECOMMIT_KEEP_MS");
    const char *from = "env";
    unsigned long cap = 0, age = ms ? strtoul(ms, NULL, 10) : 2000;

    if (mib) {
        cap = jkiv_keep_parse(mib);
    } else if (config_dir) {
        char path[4096], text[16];
        FILE *file;
        size_t n;

        from = "file";
        if (snprintf(path, sizeof(path), "%s/pw_decommit_keep", config_dir) < (int)sizeof(path) &&
            (file = fopen(path, "r"))) {
            n = fread(text, 1, sizeof(text) - 1, file);
            fclose(file);
            text[n] = 0;
            cap = jkiv_keep_parse(text);
        }
    }
    if (!cap) return;
    if (cap > 2048) cap = 2048;
    if (!age || age > 60000) age = 2000;
    pw_wine_dmem_keep_config(&dmem, (size_t)cap << 20, (uint64_t)age * 1000000u, jkiv_keep_now_ns);
    fprintf(stderr, "wine-ps5: jkiv-decommit-keep %lu MiB, %lu ms (%s)\\n", cap, age, from);
}

void __wine_ps5_dmem_region(void *base, size_t size)
''', 'glue region fn')

    os.makedirs(out, exist_ok=True)
    for name, text in (('pw_wine_dmem.c', c), ('pw_wine_dmem.h', h), ('pw_wine_dmem_glue_ps4.c', g)):
        with open(os.path.join(out, name), 'w', newline='\n') as f:
            f.write(text)


if __name__ == '__main__':
    main()
