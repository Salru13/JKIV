"""JKIV_PROD: the JKIV 1.00 prod variant of the VCNE client d3d9.dll (GTA IV / VC only).

Used by native288-claude/frame260build.py when JKIV_PROD=1 (engine/apply_jkivprod.py installs this file and the hook
into a copy of the vcne-vpshadow2 tree, the source of client 8b6ab5d1). The bench build (JKIV_PROD unset) is unchanged.

transform(text) runs on every generated source (the 8 recompiled objects plus the two product objects):
  1. env: every read of a DXVK_PS4_* / BLUR_* name outside CLIENT_KEEP reads as unset (env::getEnvVar -> std::string(),
     getenv -> nullptr, GetEnvironmentVariableA -> 0). CLIENT_KEEP = the names the JKIV launcher sets for the client
     (jkiv/engines/std-38/engine.ini.in [common]/[hud.on]); e0828479 behaves the same, since there the launcher sets
     no other name. The knob, its code and its strings drop out.
  2. game identity: the Blur.exe 1.0 (PE stamp 0x4bfc8ea9) and speed.exe v1.3 (0x438e4c8c) checks fold to their
     GTA IV / VC result (false), so every fixed-address patch for those games is dead code.
  3. LITERALS: exact log-text rewrites (foreign names in log lines that stay live), each asserted.
Compiled with -DJKFLOW_PRODUCT=1 (dev threads/files: dxn_stage.txt, watchdog, grab, capture mode, hang watch,
autopad/typein, blur-tweaks, pending marker, crossing bench, fg dump) and linked with -s.
"""
import re

CLIENT_KEEP = frozenset({
    'DXVK_PS4_NATIVE', 'DXVK_PS4_NATIVE_DEFAULT', 'DXVK_PS4_NATIVE_ENC_WORKER', 'DXVK_PS4_NATIVE_FX_WORKER',
    'DXVK_PS4_NATIVE_PRESENT_ASYNC', 'DXVK_PS4_NATIVE_ENC_SPLIT', 'DXVK_PS4_NATIVE_FX_DEDUPE',
    'DXVK_PS4_NATIVE_FX_BATCH', 'DXVK_PS4_NATIVE_PIN_STAMP', 'DXVK_PS4_NATIVE_FX_LITE',
    'DXVK_PS4_NATIVE_FX_BRACKET_LITE', 'DXVK_PS4_NATIVE_WAIT_SLEEP_US', 'DXVK_PS4_NATIVE_BUFDROP',
    'DXVK_PS4_NATIVE_DEADLATCH', 'DXVK_PS4_NATIVE_BUFVA', 'DXVK_PS4_NATIVE_RING_MIB',
    'DXVK_PS4_NATIVE_PRESENT_BYPASS', 'DXVK_PS4_NATIVE_VP_SHADOW', 'DXVK_PS4_NATIVE_DEDUPE',
    'DXVK_PS4_RACE_LOCK', 'DXVK_PS4_FPS_HUD', 'DXVK_PS4_SERVER_ENV'})

_CPP_READ = re.compile(r'env::getEnvVar\("((?:DXVK_PS4|BLUR)_[A-Z0-9_]+)"\)')
_C_READ = re.compile(r'(?<![A-Za-z0-9_])(?:std::)?getenv\("((?:DXVK_PS4|BLUR)_[A-Z0-9_]+)"\)')
_W_READ = re.compile(r'GetEnvironmentVariableA\("((?:DXVK_PS4|BLUR)_[A-Z0-9_]+)",\s*\w+,\s*(?:sizeof\(\w+\)|\w+)\)')

# Exe identity: Blur.exe 1.0 and speed.exe v1.3 PE time stamps. '== stamp' only stands in '&&' chains and
# '!= stamp' only in '||' chains (asserted), so '&& false' / '|| true' give the GTA IV / VC value of the chain.
STAMPS = ('0x4bfc8ea9u', '0x438e4c8cu')

# Exact rewrites (old, new): indirect env reads and log text. Each must occur exactly once in the source that holds
# it; USED counts the hits over the build (every entry must be used once: checked by the build hook's manifest).
LITERALS = [
    # jk4NencPinSelf260(dev, key, who): the key is DXVK_PS4_NATIVE_ENC_CPU / _ENC_CPU_B / _GAME_CPU (core pinning
    # experiment, not in CLIENT_KEEP): reads as unset, the function returns at once as with the knob unset.
    ('  void jk4NencPinSelf260(DxnDevice260* d, const char* key, const char* who) {\n'
     '    const std::string v = env::getEnvVar(key);\n',
     '  void jk4NencPinSelf260(DxnDevice260* d, const char* key, const char* who) {\n'
     '    const std::string v; (void)key;   // JKIV_PROD: the pin knobs read as unset\n'),
    # The two game-identity hubs: a constant instead of the cached probe, so the compiler drops every Blur.exe /
    # speed.exe install, tick and patch behind them (blurInstallTick260 and friends). The probe answers false in
    # GTA IV and VC (image base 0x400000 but other PE stamps); only its one 'BLUR_NFS260 skipped' log line goes.
    ('    bool nfsIsSpeedExe260() {\n      static const bool speed = [] {\n',
     '    bool nfsIsSpeedExe260() {\n      return false;   // JKIV_PROD: GTA IV / VC\n      static const bool speed = [] {\n'),
    ('    bool blurIsBlurExe260() {\n      static const bool blur = [] {\n',
     '    bool blurIsBlurExe260() {\n      return false;   // JKIV_PROD: GTA IV / VC\n      static const bool blur = [] {\n'),
    # dxnStateCacheBit260 (live): DXVK_STATE_CACHE_PATH equal to the old bench dev root counted as 'no path'. The
    # same rewrite as e0828479 (engine_prod.py: /data/blurdev -> /dev/null/off): identical behaviour.
    ('    if (path.empty() || path == "/data/blurdev") return 0u;\n',
     '    if (path.empty() || path == "/dev/null/off") return 0u;\n'),
    # log text only (JKIV_DXN_MENU status line; logs on)
    ('"(unset: server uses /data/blurdev)"', '"(unset: server default)"'),
    # JKIV_DXN_MODULES log line: drop the Blur S7 module lookup (GetModuleHandleA of a module GTA IV / VC never load)
    ('      " d3d9_blur_dxvk.dll(S7)=", blurDxnHex260(uintptr_t(GetModuleHandleA("d3d9_blur_dxvk.dll"))),\n', ''),
]

# Game-identity calls -> the constant (early-folded, so the compiler drops the Blur/speed.exe code behind them).
CALLS_FALSE = ('blurIsBlurExe260', 'nfsIsSpeedExe260')

# Foreign-game / dev entry points stubbed with a 'return;' as first statement (each is inert in GTA IV / VC:
# speed.exe or Blur.exe identity false, or its env knob reads as unset). The body becomes unreachable and its
# helpers, hooks and strings drop out.
STUBS = ('nfsDrivesInstall260',      # speed.exe GetLogicalDrives fix (identity / DXVK_PS4_NFS_DRIVES*)
         'nfsTimingInstall260',      # DXVK_PS4_NFS_TIMING
         'nfsFastCullInstall260',    # DXVK_PS4_NFS_FASTCULL (speed.exe x87 cull)
         'nfsSseBoxInstall260',      # DXVK_PS4_NFS_FASTCULL bits 2-7
         'nfsEnvFacesInstall260',    # speed.exe env cube faces
         'jk4GtTick260',             # DXVK_PS4_NFS_GTPROF
         'blurPhaseInstall260',      # DXVK_PS4_PHASE_TIME (Blur.exe)
         'blurSplitLodTick260',      # DXVK_PS4_SPLIT_LOD (Blur.exe)
         'blurSplitCap260',          # Blur.exe split-screen cap (identity false: refused on first call, one log line)
         'nfsShadowDetailTick260',   # speed.exe shadow cap (identity false)
         'nfsShadowGateTick260',     # speed.exe shadow gate report (identity false)
         'nfsPacePresented260')      # DXVK_PS4_NFS_PACE (speed.exe pacing)
STUB_USED = {}
USED = {}

# Extra product objects (frame260build.product_objects rows: rel, recorded label or None = dxvk_context's command,
# exact edits, include). config.cpp: upstream DXVK's app-profile table without its two Need for Speed rows (they
# match only NFS16.exe / nfs3.exe; GTAIV.exe and gta-vc.exe get the same profile as before).
EXTRA_OBJECTS = (
    ('src/util/config/config.cpp', None,
     [('    /* Need for Speed 2015                        */\n'
       '    { R"(\\\\NFS16\\.exe$)", {{\n'
       '      { "dxgi.nvapiHack",                   "False" },\n'
       '    }} },\n', ''),
      ('    /* Need For Speed 3 modern patch            */\n'
       '    { R"(\\\\nfs3\\.exe$)", {{\n'
       '      { "d3d9.enableDialogMode",          "True" },\n'
       '    }} },\n', '')],
     '-I../src/util/config'),
)

REMOVED = set()


def _env(text):
    def sub(repl):
        def f(m):
            if m.group(1) in CLIENT_KEEP:
                return m.group(0)
            REMOVED.add(m.group(1))
            return repl
        return f
    text = _CPP_READ.sub(sub('std::string()'), text)
    text = _C_READ.sub(sub('((const char*)nullptr)'), text)
    text = _W_READ.sub(sub('((DWORD)0)'), text)
    return text


def _identity(text):
    lines = text.split('\n')
    for i, line in enumerate(lines):
        for st in STAMPS:
            if '== ' + st in line:
                s = line.lstrip()
                # an && chain: the line starts with '&&', or is 'return <a> == stamp && <b>;'
                assert s.startswith('&&') or (s.startswith('return ') and '== ' + st + ' && ' in s), line
                assert line.count('== ' + st) == 1, line
                lines[i] = line.replace('== ' + st, '== ' + st + ' && false')
            if '!= ' + st in line:
                assert line.lstrip().startswith('||'), line
                assert line.count('!= ' + st) == 1, line
                lines[i] = line.replace('!= ' + st, '!= ' + st + ' || true')
    return '\n'.join(lines)


def _literals(text):
    for old, new in LITERALS:
        n = text.count(old)
        if n:
            assert n == 1, (old, n)
            USED[old] = USED.get(old, 0) + 1
            text = text.replace(old, new)
    return text


# Type / function names that reach the binary through RTTI (std::shared_ptr control block, std::function lambda).
IDENTS = [('BlurVpBatch260', 'VpBatchJ260'), ('blurVpPoolRun260', 'vpPoolRunJ260')]

# Text inside C/C++ string literals (log tags and log text only: every env name that survives is in CLIENT_KEEP and
# holds none of these). STRLIT_CHANGED records every literal changed (old -> new) for the review list.
STRLIT = [('BLUR_', 'JKIV_'), ('JK4_', 'JKIV_'), ('NFS_', 'SPD_'), (' blur=', ' game='),
          ('unexpected Blur.exe', 'unexpected game image'), ('MODULES Blur.exe=', 'MODULES exe='),
          (' (DXVK_PS4_NATIVE_LATENCY)', ' (latency default)'), ('not speed.exe v1.3', 'not the expected image'),
          (' speed_exe=', ' image_ok='), ('X360Stuff.asi', 'face hook module'),
          ('DXVK_PS4_SPD_ENVFACES_X360=0 renders', 'knob 0 renders')]
STRLIT_CHANGED = {}


def _calls_stubs(text):
    for name in CALLS_FALSE:
        text = re.sub(r'(?<!bool )\b%s\(\)' % name, 'false', text)
    for name in STUBS:
        pat = re.compile(r'^([ \t]*)void %s\(([^)\n]*)\) \{\n' % name, re.M)
        m = pat.findall(text)
        if m:
            assert len(m) == 1, (name, len(m))
            STUB_USED[name] = STUB_USED.get(name, 0) + 1
            text = pat.sub(lambda g: g.group(0) + g.group(1) + '  return;   // JKIV_PROD: inert in GTA IV / VC\n', text)
    return text


def _idents(text):
    for old, new in IDENTS:
        assert not re.search(r'\b%s\b' % new, text), new
        text = re.sub(r'\b%s\b' % old, new, text)
    return text


def _strlits(text):
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(text[i:j]); i = j
        elif text.startswith('/*', i):
            j = text.find('*/', i + 2) + 2
            assert j > 1
            out.append(text[i:j]); i = j
        elif c == '#' and text[text.rfind('\n', 0, i) + 1:i].strip() == '':
            j = text.find('\n', i)   # preprocessor line (#include "..." untouched)
            j = n if j < 0 else j
            out.append(text[i:j]); i = j
        elif c == 'R' and text.startswith('R"', i) and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == '_')):
            d = text[i + 2:text.index('(', i)]
            j = text.index(')' + d + '"', i) + len(d) + 2
            out.append(text[i:j]); i = j   # raw strings: none expected in our sources; left as is
        elif c == "'" and not (i and (text[i - 1].isalnum())):
            j = i + 1
            while text[j] != "'":
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1]); i = j + 1
        elif c == '"':
            j = i + 1
            while text[j] != '"':
                j += 2 if text[j] == '\\' else 1
            lit = text[i:j + 1]
            new = lit
            for o, r in STRLIT:
                new = new.replace(o, r)
            if new != lit:
                STRLIT_CHANGED[lit] = new
            out.append(new); i = j + 1
        else:
            j = i + 1
            while j < n and text[j] not in '/#R\'"':
                j += 1
            out.append(text[i:j]); i = j
    return ''.join(out)


def transform(text):
    crlf = '\r\n' in text
    if crlf:
        text = text.replace('\r\n', '\n')
    text = _strlits(_idents(_calls_stubs(_literals(_identity(_env(text))))))
    return text.replace('\n', '\r\n') if crlf else text
