#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Build ntdll.prx: control (must reproduce the shipped 348685f1) or a2 (jkiv-wine-2 fast waits).

Replays the logged commands of the admitted NFS hang-fix build (read-only copy RT of runtime-fix:
build-out/candidate/{server,sync,link,convert}.log) with paths moved to this tree:
  - server.c / sync.c recompiled (control: the admitted sources; a2: apply_a2.py output). File-prefix
    maps keep __FILE__/DWARF on the admitted paths, so no new path strings enter the module;
  - pw_wine_dl.o, glue and signal objects copied unchanged from the admitted build;
  - the 13 native248 shims from build_shims.sh (N248);
  - link -> clockfix260 (3 bytes in monotonicNow) -> create-fself-repro.
  a2_build.py control|a2|a3 OUT
a3 = a2 + jkiv-wine-3 decommit hysteresis: apply_keep.py on pw_wine_dmem.c/.h (native248 shim source)
and the dmem glue; both recompiled, each with a control compile of the unmodified source that must
equal the admitted object (glue 337d008e, shim = N248 heap pw_wine_dmem.o).
"""
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

HOME = Path.home()
B = HOME / 'orbis-win-host-bootstrap'
G = B / 'orbis-win-9749fcd'
RT = HOME / 'jkiv-wine2/rtfix'
N248 = HOME / 'jkiv-wine2/n248/prx'
CAND = RT / 'build-out/candidate'
OLD_RT = str(HOME / 'nfsmw-bench/runtime-fix')
OLD_N248 = str(HOME / 'orbis-win-host-bootstrap/native248-build-wine/prx')
CWD = B / 'jkpro-iphlpapi-r4/build'   # same configure tree (srcdir native247): generated include/ only
HERE = Path(__file__).resolve().parent
EXPECT_PRX = '348685f1a1c95f55'
CLOCK_SYMBOL = '_ZN12_GLOBAL__N_112monotonicNowEP8timespec'
PS5 = B / 'prospero-win-108194e/wine/ps5'
GLUE_O = '337d008e4fd0fedd8d8444cae3a602d6cac472afec4d5c78a23456f88650e192'
SPACED = os.environ.get('JKIV_SHARED_NATIVE_SRC', '')   # shared-orbis-9749fcd/src/native of the earlier native-wine work
A2_IMPORTS = {'_umtx_op', 'NtQuerySystemTime', 'pthread_create', 'pthread_detach', 'pthread_join', 'usleep'}

ENV = dict(os.environ, PW_PS4_ROOT=str(G), MESA_BUILD=str(G / 'mesa-build'),
           OO_PS4_TOOLCHAIN=str(G / 'sdk/orbis-sdk-v1/sdk'), PW_PRX_LINK='1', PW_SHARED_LIBC='1',
           PW_PRX_STUBS='-L' + str(B / 'native288-standard-handles/empty-stubs') + ' -Wl,--as-needed',
           LLVM_OBJCOPY='llvm-objcopy-18')
ENV['PATH'] = str(B / 'private-bin') + ':' + str(B / 'deps/rootfs/usr/bin') + ':' + ENV['PATH']


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


def logged(name, out, src):
    line = (CAND / name).read_text().split('\n', 1)[0].replace(SPACED, shlex.quote(SPACED))
    line = line.replace(OLD_RT + '/build-out/candidate', str(out)).replace(OLD_RT + '/src', str(src))
    line = line.replace(OLD_N248, str(N248))
    assert OLD_RT not in line and OLD_N248 not in line, name
    return shlex.split(line)


def run(cmd, log, cwd=CWD):
    r = subprocess.run(cmd, cwd=cwd, env=ENV, capture_output=True, text=True)
    Path(log).write_text(' '.join(cmd) + '\n' + r.stdout + r.stderr)
    if r.returncode:
        raise SystemExit('failed %s\n%s' % (cmd[0][-30:], r.stderr[-3000:]))


def clockfix(elf):
    data = bytearray(elf.read_bytes())
    for line in subprocess.check_output(['llvm-nm-18', '--print-size', str(elf)], text=True).splitlines():
        f = line.split()
        if len(f) == 4 and f[3] == CLOCK_SYMBOL:
            start, size = int(f[0], 16), int(f[1], 16)
            break
    else:
        raise SystemExit('clock symbol missing')
    phoff, ent, cnt = (int.from_bytes(data[a:b], 'little') for a, b in ((32, 40), (54, 56), (56, 58)))
    for i in range(cnt):
        p = data[phoff + i * ent:phoff + (i + 1) * ent]
        off, va, fsz = (int.from_bytes(p[a:a + 8], 'little') for a in (8, 16, 32))
        if int.from_bytes(p[0:4], 'little') == 1 and va <= start < va + fsz:
            at = start - va + off
            break
    else:
        raise SystemExit('clock not file-backed')
    hits = [m.start() for m in re.finditer(rb'\x48\x2b\x05....\x48\x8b\x35', bytes(data[at:at + size]), re.S)]
    assert len(hits) == 1, hits
    data[at + hits[0]:at + hits[0] + 3] = b'\x0f\x1f\x80'
    elf.write_bytes(data)


def undefined(elf):
    return set(subprocess.check_output(['llvm-nm-18', '-u', str(elf)], text=True).split()) - {'U', 'w', 'v'}


def keep_build(out, src):
    keep = out / 'keep'
    subprocess.run([sys.executable, '-I', str(HERE / 'apply_keep.py'), str(PS5 / 'pw_wine_dmem.c'),
                    str(PS5 / 'pw_wine_dmem.h'), str(RT / 'src/pw_wine_dmem_glue_ps4.c'), str(keep)], check=True)
    cc = str(G / 'build/ps4-wine-sdk/bin/prospero-clang')
    shim = [cc, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-fPIC', '-c']
    run(shim + [str(PS5 / 'pw_wine_dmem.c'), '-o', str(out / 'dmem-control.o')], out / 'dmem-control.log')
    assert sha(out / 'dmem-control.o') == sha(N248 / 'heap/pw_wine_dmem.o'), 'dmem shim control differs'
    run(shim + ['-I' + str(keep), str(keep / 'pw_wine_dmem.c'), '-o', str(out / 'pw_wine_dmem.o')],
        out / 'dmem.log')
    ctl = out / 'glue-control'
    ctl.mkdir()
    shutil.copy(RT / 'src/pw_wine_dmem_glue_ps4.c', ctl / 'pw_wine_dmem_glue_ps4.c')
    for h in (RT / 'src').glob('*.h'):
        shutil.copy(h, ctl / h.name)
    g = logged('glue.log', ctl, ctl)
    run(g, out / 'glue-control.log')
    assert sha(ctl / 'pw_wine_dmem_glue_ps4.o') == GLUE_O, 'glue control differs'
    shutil.copy(keep / 'pw_wine_dmem_glue_ps4.c', src / 'pw_wine_dmem_glue_ps4.c')
    g = logged('glue.log', out, src)
    g[1:1] = ['-I' + str(keep)]
    run(g, out / 'glue.log')


def main():
    mode, out = sys.argv[1], Path(sys.argv[2]).resolve()
    assert mode in ('control', 'a2', 'a3')
    shutil.rmtree(out, ignore_errors=True)
    src = out / 'src'
    (out / 'spin-src').mkdir(parents=True)
    src.mkdir()
    for h in (RT / 'src').glob('*.h'):   # hang-fix headers (pw_section_guard.h, pw_exec_scratch.h)
        shutil.copy(h, src / h.name)
    if mode == 'control':
        shutil.copy(RT / 'src/server.c', src / 'server.c')
        shutil.copy(CAND / 'spin-src/sync.c', out / 'spin-src/sync.c')
    if mode != 'control':
        base = out / 'a2-in'
        base.mkdir()
        shutil.copy(RT / 'src/server.c', base / 'server.c')
        shutil.copy(CAND / 'spin-src/sync.c', base / 'sync.c')
        shutil.copy(CAND / 'spin-src/pw258_sync_spin.inc', base / 'pw258_sync_spin.inc')
        subprocess.run([sys.executable, '-I', str(HERE / 'apply_a2.py'), str(base),
                        str(B / 'native247-wine-source/server/event.c'), str(out / 'a2')], check=True)
        for f in ('server.c', 'pw_fastwait.h', 'pw_fastwait_ntdll.inc'):
            shutil.copy(out / 'a2/ntdll' / f, src / f)
        shutil.copy(out / 'a2/ntdll/sync.c', out / 'spin-src/sync.c')
        shutil.copy(out / 'a2/ntdll/pw_fastwait.h', out / 'spin-src/pw_fastwait.h')
    for d in (src, out / 'spin-src'):
        shutil.copy(CAND / 'spin-src/pw258_sync_spin.inc', d / 'pw258_sync_spin.inc')
    for o in ('pw_wine_dl.o', 'pw_wine_dmem_glue_ps4.o', 'signal_x86_64.o'):
        shutil.copy(CAND / o, out / o)
    srv = logged('server.log', out, src)
    srv[1:1] = ['-ffile-prefix-map=%s=%s/src' % (src, OLD_RT)]
    srv[1:1] = ['-I' + str(HERE / 'sdkfix')]
    if mode != 'control':
        srv[1:1] = ['-iquote', str(B / 'native264-assembled-r5/dlls/ntdll/unix')]
    run(srv, out / 'server.log')
    syn = logged('sync.log', out, src)
    syn[1:1] = ['-I' + str(HERE / 'sdkfix')]
    run(syn, out / 'sync.log')
    if mode == 'a3':
        keep_build(out, src)
    link = logged('link.log', out, src)
    if mode == 'a3':
        old = str(N248 / 'heap/pw_wine_dmem.o')
        assert link.count(old) == 1
        link[link.index(old)] = str(out / 'pw_wine_dmem.o')
    run(link, out / 'link.log')
    elf = out / 'candidate.elf'
    clockfix(elf)
    conv = logged('convert.log', out, src)
    conv = [str(G / 'scripts/create-fself-repro.sh')] + conv[1:] if conv[0].endswith('.sh') else conv
    run(['sh'] + conv, out / 'convert.log', cwd=out)
    ref_imports = undefined(CAND / 'candidate.elf')
    res = {'mode': mode, 'prx_sha256': sha(out / 'ntdll.prx'), 'prx_bytes': (out / 'ntdll.prx').stat().st_size,
           'server_o_same_as_admitted': sha(out / 'server.o') == sha(CAND / 'server.o'),
           'sync_o_same_as_admitted': sha(out / 'sync.o') == sha(CAND / 'sync.o'),
           'new_imports': sorted(undefined(elf) - ref_imports),
           'dropped_imports': sorted(ref_imports - undefined(elf))}
    res['prx_is_shipped_348685f1'] = res['prx_sha256'].startswith(EXPECT_PRX)
    (out / 'manifest.json').write_text(json.dumps(res, indent=2) + '\n')
    print(json.dumps(res, indent=2))
    if mode == 'control':
        assert res['prx_is_shipped_348685f1'], 'control does not reproduce 348685f1'
    else:
        allowed = A2_IMPORTS | ({'strtoul', 'fopen', 'fread', 'fclose', 'snprintf', 'strcmp'} if mode == 'a3' else set())
        assert set(res['new_imports']) <= allowed and not res['dropped_imports'], res


if __name__ == '__main__':
    main()
