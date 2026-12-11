#!/usr/bin/env python3
"""JKIV_PROD server build: the JKIV 1.00 prod twin of the VC dskip server (2a8cf523, switch "diet scfast dskip")
made at SOURCE level instead of by equal-length string swaps in the built PRX (tools/jkiv_rt/engine_prod.py).

  cp -a ~/vcne-bench/engine/src/vcne-dskip ~/vcne-bench/engine/src/jkiv-srvprod
  python3 engine/jkiv_prod_server.py apply ~/vcne-bench/engine/src/jkiv-srvprod
  JKIV_PROD=1 bash engine/build_server.sh jkiv-srvprod server-jkiv-srvprod

What changes against the dev tree (behaviour for the launcher's settings = the prod twin 1bfd8c92):
  1. string literals: the prod twin's own rewrite() (engine_prod.py, copied into the tree, so the map is the
     same one): switch file /data/JKIV/System/engine/flags.txt, cache fallback /data/JKIV/System//,
     /data/blurdev -> /dev/null/off, orbis-compat env files -> /dev/null/..., BLUR_ -> JKIV_, NFS_ -> SPD_;
     then the remaining Blur/NFS/JK4 words in literals -> Jkiv/Spd/Jkx (log text, the exe identity
     /app0/Blur.exe -> /app0/Jkiv.exe: no upstream app profile can match either, every profile regex
     starts with a backslash).
  2b. every fopen of the twin's dead dev root /dev/null/off/... (grab.req, blur_logs.on, dxvk.conf) is a null
     FILE* at compile time (the twin's open always fails: /dev/null is not a directory).
  2. env reads compiled out (read as unset): every DXVK_PS4_* dev knob the twin kills (DIAG, FRAME_LOG,
     AUTOTEST, CENSUS, GRAB, ...) and every Blur/NFS-only knob (DXVK_PS4_BLUR_*, DXVK_PS4_NFS_*, NFS_*).
     Kept: DXVK_PS4_FPS_HUD / LOGS / LOG_DIR and every other non-dev DXVK_PS4_* knob (as in the twin).
  3. identifiers: Blur/blur/BLUR -> Jkiv/jkiv/JKIV, NFS/Nfs/nfs -> SPD/Spd/spd, Jk4/jk4 -> Jkx/jkx
     (pure renames: exported symbol and RTTI names, e.g. BlurVpBatch260, blurCtx*260).
  4. per-game code out: the Blur composite-shader LUT bypass (six Blur shader hashes) is constant false;
     the NFS16 / nfs3 upstream app profiles are removed; the Blur.dxvk-cache seed (PE-side cache of Blur)
     never opens a file; the existing JKFLOW_PRODUCT guards also apply to JKIV_PROD (no screen grab, no
     dev dxvk.conf fallback, no start-up primitive benchmarks, no exception self-test switch, no dev HUD),
     except dxn_logs_on (logs stay: DXVK_PS4_LOGS=1 or JKIV_LOGS=1, as in the twin).
  5. prebuilt archives (no compile flag reaches them): equal-length post-link edits, the twin's map
     (/home/runner/ from LLVM libunwind asserts -> /build/ci-rt/, orbis-compat env files, /data/orbis-compat/).
"""
import os
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
try:
    import engine_prod as _twin   # the prod twin's string map (copied next to this file by apply)
except ImportError:
    sys.path.insert(0, str(HERE.parent / 'tools' / 'jkiv_rt'))
    import engine_prod as _twin   # noqa: E402

MARK = 'JKIV_PROD server'

# ---- 2. env reads compiled out
def unset_name(name):
    if name.startswith('DXVK_PS4_'):
        if name in _twin.KEEP:
            return False
        if _twin.DEV.search(name[9:]):
            return True
        return bool(re.match(r'DXVK_PS4_(BLUR|NFS)_', name))
    return name.startswith('NFS_')


_C_READ = re.compile(r'(?<![A-Za-z0-9_:])(?:std::|::)?getenv\(\s*"([A-Za-z0-9_]+)"\s*\)')
_CPP_READ = re.compile(r'(?<![A-Za-z0-9_:])(?:dxvk::)?env::getEnvVar\(\s*"([A-Za-z0-9_]+)"\s*\)')


def rewrite_env(text, removed):
    def sub(rep):
        def f(m):
            if not unset_name(m.group(1)):
                return m.group(0)
            removed.add(m.group(1))
            return rep
        return f
    text = _CPP_READ.sub(sub('std::string()'), text)
    return _C_READ.sub(sub('((const char*)nullptr)'), text)


# ---- 1 / 3. literals and identifiers
WORDS = [('BLUR', 'JKIV'), ('Blur', 'Jkiv'), ('blur', 'jkiv'), ('NFS', 'SPD'), ('Nfs', 'Spd'), ('nfs', 'spd'),
         ('JK4', 'JKX'), ('Jk4', 'Jkx'), ('jk4', 'jkx')]
ID_KEEP = {'JKFLOW_PRODUCT', 'jkflow_product'}


def words(s):
    for o, n in WORDS:
        s = s.replace(o, n)
    return s


def literal(s):
    return words(_twin.rewrite(s))


TOKEN = re.compile(r'(?P<com>//[^\n]*|/\*.*?\*/)'
                   r'|(?P<raw>R"(?P<d>[^(\s"]{0,16})\(.*?\)(?P=d)")'
                   r'|(?P<str>"(?:[^"\\\n]|\\.)*")'
                   r"|(?P<chr>'(?:[^'\\\n]|\\.){1,4}')"
                   r'|(?P<inc>^[ \t]*#[ \t]*include[^\n]*)'
                   r'|(?P<id>[A-Za-z_][A-Za-z0-9_]*)', re.S | re.M)


def transform(text, stats):
    text = rewrite_env(text, stats.setdefault('env_unset', set()))

    def f(m):
        k = m.lastgroup
        g = m.group(0)
        if k == 'str':
            body = g[1:-1]
            new = literal(body)
            if new != body:
                stats['literals'] = stats.get('literals', 0) + 1
            return '"' + new + '"'
        if k == 'id':
            if g in ID_KEEP:
                return g
            new = words(g)
            if new != g:
                stats.setdefault('ids', set()).add(g)
            return new
        if k == 'raw' and re.search(r'(?i)blur|nfs|jk4', g):
            stats.setdefault('raw_left', []).append(g[:60])
        return g
    text = TOKEN.sub(f, text)
    # an fopen of the twin's dead dev root (/dev/null/off/...: no directory, every open fails) is compiled out
    def dead_open(m):
        stats['dead_opens'] = stats.get('dead_opens', 0) + 1
        return '((FILE*)nullptr)'
    return _DEAD_OPEN.sub(dead_open, text)


_DEAD_OPEN = re.compile(r'(?<![A-Za-z0-9_:])(?:std::|::)?fopen\(\s*"/dev/null/off/[^"]*"\s*,\s*"[^"]*"\s*\)')


# ---- 4. per-game code out (exact anchors, applied before the generic pass)
STAGED_EDITS = [
    ('util/config/config.cpp',
     '    /* Need for Speed 2015                        */\n'
     '    { R"(\\\\NFS16\\.exe$)", {{\n'
     '      { "dxgi.nvapiHack",                   "False" },\n'
     '    }} },\n', ''),
    ('util/config/config.cpp',
     '    /* Need For Speed 3 modern patch            */\n'
     '    { R"(\\\\nfs3\\.exe$)", {{\n'
     '      { "d3d9.enableDialogMode",          "True" },\n'
     '    }} },\n', ''),
    ('dxso/dxso_compiler.cpp',
     '    m_blurLutBypass = (fileName == "FS_287a5b381567b28185c2ff27be7410ed2a85dfe7"\n'
     '      || fileName == "FS_2c05ce3aba1cc457414c9eb53d80a5d49894a679"\n'
     '      || fileName == "FS_437ae5270a46dcd2c9c93af53afd6e4b83b5d037"\n'
     '      || fileName == "FS_b9c885312f0c8b0c4702dbe4dca92b0a92ce7104"\n'
     '      || fileName == "FS_c4df7a8a6f58a998d6f6689442f7e26b2997954e"\n'
     '      || fileName == "FS_32bc5e235314e9a57269592eac6d5b20db94c9c6");\n',
     '    m_blurLutBypass = false;   // JKIV_PROD: the Blur composite-shader LUT bypass is out\n'),
    ('dxvk/dxvk_state_cache.cpp',
     '    const std::string src = dst.substr(0, dst.rfind(\'/\') + 1) + "Blur.dxvk-cache";\n'
     '    FILE* in = std::fopen(src.c_str(), "rb");\n',
     '    FILE* in = nullptr;   // JKIV_PROD: no PE-side (Blur) cache to seed from\n'),
]


def stage(src, log=print):
    """Staged DXVK tree (WORK/src), after PATCHES: per-game edits, then env / literal / identifier pass."""
    src = Path(src)
    for rel, old, new in STAGED_EDITS:
        f = src / rel
        t = f.read_text()
        assert t.count(old) == 1, f'{MARK}: staged anchor in {rel}: found {t.count(old)}: {old[:60]!r}'
        f.write_text(t.replace(old, new))
    stats = {}
    n = 0
    for f in sorted(src.rglob('*')):
        if f.suffix in ('.cpp', '.h', '.c') and f.is_file():
            t = f.read_text()
            new = transform(t, stats)
            if new != t:
                f.write_text(new)
                n += 1
    log(f'stage: {MARK}: {n} staged files rewritten, env unset {sorted(stats.get("env_unset", ()))}, '
        f'{stats.get("literals", 0)} literals, {len(stats.get("ids", ()))} identifiers renamed', flush=True)
    assert not stats.get('raw_left'), stats['raw_left']
    return stats


# ---- 5. post-link equal-length edits (prebuilt archives only)
def postlink_edits():
    edits = [(b'/home/runner/', b'/build/ci-rt/', None)]
    for o, n in _twin.PATHS:
        if o.startswith('/data/orbis') or o.endswith('-env.txt'):
            edits.append((o.encode() + (b'\0' if not o.endswith('/') else b''),
                          n.encode() + (b'\0' if not o.endswith('/') else b''), 'any'))
    for e in edits:
        assert len(e[0]) == len(e[1]), e
    return edits


# ---- apply: tree copy + build hook
GUARD_FILES = ['dxvknative_hud.cpp', 'dxvknative_prim.cpp', 'dxvknative_replay.cpp']
BUILD_EDITS = [
    ("PRODUCT = jkflow_product.PRODUCT\n",
     "PRODUCT = jkflow_product.PRODUCT\n"
     "# JKIV_PROD server (../jkiv_prod_server.py): JKIV_PROD=1 = the JKIV 1.00 prod server; unset: unchanged.\n"
     "JKIV = os.environ.get('JKIV_PROD') == '1'\n"
     "if JKIV:\n"
     "    assert not PRODUCT, 'JKIV_PROD and JKFLOW_PRODUCT exclude each other'\n"
     "    import jkiv_prod_server  # noqa: E402\n"),
    ("PRODUCT_CFLAGS = ['-DJKFLOW_PRODUCT=1'] + jkflow_product.prefix_map_flags(str(HERE.parent.parent.parent)) if PRODUCT else []\n",
     "PRODUCT_CFLAGS = ['-DJKFLOW_PRODUCT=1'] + jkflow_product.prefix_map_flags(str(HERE.parent.parent.parent)) if PRODUCT else []\n"
     "if JKIV:   # JKIV_PROD server\n"
     "    PRODUCT_CFLAGS = ['-DJKIV_PROD=1'] + jkflow_product.prefix_map_flags(str(HERE.parent.parent.parent))\n"),
    ("    if PRODUCT:\n        for rel, anchor, repl in PRODUCT_PATCHES:\n",
     "    if JKIV:   # JKIV_PROD server: staged-source prod pass\n"
     "        jkiv_prod_server.stage(WORK / 'src')\n"
     "    if PRODUCT:\n        for rel, anchor, repl in PRODUCT_PATCHES:\n"),
    ("    if PRODUCT:\n        # Prebuilt toolchain archives reach no compile flag",
     "    if PRODUCT or JKIV:\n        # Prebuilt toolchain archives reach no compile flag"),
    ("        # Control first, with the exact arguments of the real run",
     "        if JKIV:   # JKIV_PROD server: the prod twin's map for the prebuilt archives\n"
     "            edits = jkiv_prod_server.postlink_edits()\n"
     "        # Control first, with the exact arguments of the real run"),
    ("            assert n > 0 and (count is None or n == count), (old, n)\n",
     "            assert (count == 'any') or (n > 0 and (count is None or n == count)), (old, n)\n"),
    ("    if PRODUCT:\n        a, b = control.read_bytes(), prx.read_bytes()\n",
     "    if PRODUCT or JKIV:\n        a, b = control.read_bytes(), prx.read_bytes()\n"),
]


def _edit_file(f, pairs, marker):
    s = f.read_text()
    if marker in s:
        print('already applied:', f.name)
        return
    for old, new in pairs:
        assert s.count(old) == 1, f'{MARK} anchor in {f.name}: found {s.count(old)}: {old[:70]!r}'
        s = s.replace(old, new)
    f.write_text(s)
    print('patched:', f.name)


def apply(tree):
    nw = Path(tree).expanduser() / 'native-wine'
    D = nw / 'native-dxvk'
    assert (D / 'vcne_dskip_patches.py').exists(), 'the JKIV prod server is built from the dskip tree (2a8cf523)'
    for f in (HERE / 'jkiv_prod_server.py', HERE.parent / 'tools/jkiv_rt/engine_prod.py',
              HERE.parent / 'tools/jkiv_rt/fself_strswap.py'):
        shutil.copy2(f, nw / f.name)
        print('copied:', f.name)
    _edit_file(D / 'build_native_dxvk.py', BUILD_EDITS, 'JKIV_PROD server')
    # the JKFLOW_PRODUCT guards (dev features) also for JKIV_PROD, except dxn_logs_on (dxvknative_unix.cpp)
    for name in GUARD_FILES:
        f = D / name
        s = f.read_text()
        if 'defined(JKIV_PROD)' in s:
            print('already applied:', name)
            continue
        n1, n2 = s.count('#ifdef JKFLOW_PRODUCT'), s.count('#ifndef JKFLOW_PRODUCT')
        assert n1 + n2, name
        s = s.replace('#ifdef JKFLOW_PRODUCT', '#if defined(JKFLOW_PRODUCT) || defined(JKIV_PROD)')
        s = s.replace('#ifndef JKFLOW_PRODUCT', '#if !defined(JKFLOW_PRODUCT) && !defined(JKIV_PROD)')
        f.write_text(s)
        print(f'guards: {name} ({n1 + n2})')
    # the module's own sources (compiled from the tree, not staged): env / literal / identifier pass.
    # This tree is prod-only after this step (a build without JKIV_PROD=1 is NOT the dev server).
    stats, n = {}, 0
    for f in sorted(D.rglob('*')):
        if f.suffix in ('.cpp', '.h', '.c') and f.is_file():
            t = f.read_text()
            new = transform(t, stats)
            if new != t:
                f.write_text(new)
                n += 1
    (nw / 'JKIV_PROD_TREE').write_text('prod-only tree: build with JKIV_PROD=1\n')
    print(f'tree: {n} files rewritten, env unset {sorted(stats.get("env_unset", ()))}, '
          f'{stats.get("literals", 0)} literals, {len(stats.get("ids", ()))} identifiers renamed')
    assert not stats.get('raw_left'), stats['raw_left']


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == 'apply':
        apply(sys.argv[2])
    else:
        sys.exit(__doc__)
