# SPDX-License-Identifier: LGPL-2.1-or-later
"""The JKIV edits on top of the JK4SPEED title patch (make_title_patch.sh): argv[1] = patched tree."""
import sys, re
b = sys.argv[1]
def edit(rel, pairs):
    p = f'{b}/{rel}'; s = open(p, encoding='utf-8').read()
    for a, c in pairs:
        if a not in s: raise SystemExit(f'{rel}: not found: {a[:60]!r}')
        s = s.replace(a, c)
    open(p, 'w', encoding='utf-8', newline='\n').write(s)
s = open(f'{b}/prospero/native/wine64_main.c', encoding='utf-8').read()
start = s.index('/* JK4SPEED title (launcher/title/title-jk4speed.patch)')
end = s.index('static void jk_title_layout(void);')
s = s[:start] + '''/* JKIV title (jkiv/title/title-jkiv.patch): the JKIV launcher replaces the
 * profile list; PLAY restarts into System/profiles/jkiv-<game>.profile, the
 * launcher's loader is drawn until the game's first frame (which also clears
 * the "game didn't start" marker), and the Blur direct mode of this tree is
 * off. Everything under /data/JKIV: the Wine library root (profiles/,
 * prefixes/, engine/, cache/) is System, the session logs go to
 * /data/JKIV/Logs; the title never reads or writes /data/prospero-win. */
#define JKIV_TITLE 1
#include "jk_loader.h"
#include "jk_session.h"
#define JK_TITLE_PRODUCT_ROOT "/data/JKIV"
#define JK_TITLE_DATA_ROOT "/data/JKIV/System"
#define PW_WINE64_ROOT_DATA JK_TITLE_DATA_ROOT
''' + s[end:]
s = s.replace('#ifdef JK4SPEED_TITLE', '#ifdef JKIV_TITLE')
s = s.replace('/* jk_title_host.inc: r3 state aside, the r4 folders */', '/* jk_title_host.inc: the /data/JKIV folders */')
old = '''#ifdef JKIV_TITLE
            "/data/Jk4Speed/devtools/dev.conf",
#endif
            "/data/prospero-win/dev.conf",
            "/data/homebrew/dev.conf",'''
assert old in s
s = s.replace(old, '''#ifdef JKIV_TITLE
            "/data/JKIV/System/dev.conf",
#else
            "/data/prospero-win/dev.conf",
            "/data/homebrew/dev.conf",
#endif''')
s = s.replace('''    /* r4: r3's state aside and the /data/Jk4Speed folders, before the session
     * log opens; the Wine prefix is seeded by the launcher at PATCH (jk_seed). */''', '''    /* the /data/JKIV folders, before the session log opens; the Wine
     * prefixes are seeded by the launcher at the first PLAY (jk_seed). */''')
s = s.replace('/* -> /data/Jk4Speed/Logs */', '/* -> /data/JKIV/Logs */')
assert 'Jk4Speed' not in s and 'JK4SPEED' not in s, [l for l in s.splitlines() if 'Jk4Speed' in l or 'JK4SPEED' in l]
open(f'{b}/prospero/native/wine64_main.c', 'w', encoding='utf-8', newline='\n').write(s)
edit('prospero/native/pw_diagnostics.c', [('/* JK4SPEED r4: the session ring is <root>/Logs, i.e. /data/Jk4Speed/Logs (title-jk4speed.patch) */', '/* JKIV: the session ring is <root>/Logs, i.e. /data/JKIV/Logs (title-jkiv.patch) */')])
edit('orbis/src/native/pw_wow_log_ps4.c', [('''/* Beside the title's own session logs. JK4SPEED r4 (title-jk4speed.patch):
 * those are /data/Jk4Speed/Logs, and the title writes nothing under
 * /data/prospero-win. */
#define PW_WOW_LOG_ROOT "/data/Jk4Speed"''', '''/* Beside the title's own session logs. JKIV (title-jkiv.patch): those are
 * /data/JKIV/Logs, and the title writes nothing outside /data/JKIV. */
#define PW_WOW_LOG_ROOT "/data/JKIV"''')])
print('ok')
p = f'{b}/prospero/native/wine64_main.c'; s = open(p, encoding='utf-8').read()
a = '            if (access("/data/prospero-win/mprotect-nocache", F_OK) == 0) {'
assert s.count(a) == 1
s = s.replace(a, '''#ifdef JKIV_TITLE
            /* JKIV prod: no file switches; the mprotect trust cache stays on (the default) */
            if (0) {
#else
            if (access("/data/prospero-win/mprotect-nocache", F_OK) == 0) {
#endif''')
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok2')
p = f'{b}/prospero/native/wine64_main.c'; s = open(p, encoding='utf-8').read()
a = '''            PwGameEnv cpu_env[PW_GAME_CPU_ENV_MAX];
            size_t cpu_count = pw_game_cpu_env(game, cpu_env);'''
assert s.count(a) == 1
s = s.replace(a, '''            PwGameEnv cpu_env[PW_GAME_CPU_ENV_MAX];
            size_t cpu_count = pw_game_cpu_env(game, cpu_env);
#ifdef JKIV_TITLE
            /* JKIV title env slot (design W2): variables the title sets itself, outside the
             * profile's 5 env lines; a profile line of the same name still wins (no overwrite). */
            {
                static const char *const jkiv_env[][2] = { JKIV_TITLE_ENV { NULL, NULL } };
                for (size_t i = 0; jkiv_env[i][0]; i++) {
                    (void)setenv(jkiv_env[i][0], jkiv_env[i][1], 0);
                    PS5LOG_LOG("JKIV title env %s=%s", jkiv_env[i][0], getenv(jkiv_env[i][0]));
                }
            }
#endif''')
a = '#define PW_WINE64_ROOT_DATA JK_TITLE_DATA_ROOT\n'
s = s.replace(a, a + '''/* the title's own env lines ({ "NAME", "VALUE" },), outside the profile's 5 lines.
 * 1.00: PW_PS4_FORCE_EXEC=0 for both games (lead verdict V260, late34 4.5 -> 3.0 %). */
#ifndef JKIV_TITLE_ENV
#define JKIV_TITLE_ENV { "PW_PS4_FORCE_EXEC", "0" },
#endif
''', 1)
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok3')
# I2 (design 4.3): logs off = no session ring. The launcher's switch is <root>/System/settings.ini "logs=1".
p = f'{b}/prospero/native/pw_diagnostics.c'; s = open(p, encoding='utf-8').read()
a = '''    disk_error = 0;
    /* JKIV: the session ring is <root>/Logs, i.e. /data/JKIV/Logs (title-jkiv.patch) */'''
assert s.count(a) == 1
s = s.replace(a, '''    disk_error = 0;
    /* JKIV design 4.3: ENABLE LOGS off (the default) writes no session log. The launcher's switch is
     * <root>/System/settings.ini "logs=1"; anything else = off (no file, no ring, resume stays closed). */
    {
        char settings[480], text[256];
        int on = 0;
        current[0] = 0;
        if (root && snprintf(settings, sizeof(settings), "%s/System/settings.ini", root) < (int)sizeof(settings)) {
            int sf = open(settings, O_RDONLY);
            if (sf >= 0) {
                ssize_t n = read(sf, text, sizeof(text) - 1);
                close(sf);
                if (n > 0) { text[n] = 0; on = strstr(text, "logs=1") != NULL; }
            }
        }
        if (!on) { result = 0; goto out; }
    }
    /* JKIV: the session ring is <root>/Logs, i.e. /data/JKIV/Logs (title-jkiv.patch) */''')
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok4')

# owner (r9, no dev hooks in PROD): no dev.conf anywhere. ps5log is the network log to a dev PC; the JKIV title never
# loads its config, and the library's default config paths are gone from the build.
p = f'{b}/prospero/native/wine64_main.c'; s = open(p, encoding='utf-8').read()
a = """    ps5log_config_defaults(&log_config);
    if (ps5log_load_config(ps5log_default_conf_paths, ps5log_default_conf_path_count,
                           &log_config, NULL) == 0)
        ps5log_init(&log_config, PW_TITLE_ID, PW_APP_NAME, now_ns());"""
assert s.count(a) == 1
s = s.replace(a, """#ifndef JKIV_TITLE   /* JKIV prod: no dev.conf, no network log */
""" + a + """
#else
    (void)log_config;
#endif""")
a = """#ifdef __PS4__
    /* ⚠ THE LOG SWITCH FOR PACKAGES WITHOUT /app0/dev.conf."""
assert s.count(a) == 1
s = s.replace(a, """#if defined(__PS4__) && !defined(JKIV_TITLE)   /* JKIV prod: no dev.conf */
    /* ⚠ THE LOG SWITCH FOR PACKAGES WITHOUT /app0/dev.conf.""")
open(p, 'w', encoding='utf-8', newline='\n').write(s)
p = f'{b}/prospero/native/ps5log/ps5log.h'; s = open(p, encoding='utf-8').read()
a = """const char *const ps5log_default_conf_paths[] = {
    "/app0/dev.conf",
    "/data/homebrew/dev.conf",
    "./dev.conf",
};"""
assert s.count(a) == 1
s = s.replace(a, """/* JKIV (title-jkiv.patch): no default dev.conf; an empty path opens nothing */
const char *const ps5log_default_conf_paths[] = {
    "",
};""")
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('ok5')
