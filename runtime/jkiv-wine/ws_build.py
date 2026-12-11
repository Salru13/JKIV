#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Build wineserver.prx: control (must reproduce the shipped 46edbb33) or a2 (event.c from apply_a2.py).

Lineage replayed: native266-wineserver-r1 candidate-link (kqueue fd.o) -> serverprio260 fd.o ->
clockfix260 (3 bytes in monotonicNow) -> native266 convert. The 45 server objects come from the jkpro
build tree (sha-identical to the native248 ones the receipt pins), the shims from build_shims.sh
(sha-identical to the receipt pins). a2 recompiles server/event.c with the receipt's fd.c flags.
  ws_build.py control|a2 OUT
"""
import json
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import a2_build as a  # noqa: E402  (ENV, run, clockfix, sha, undefined)

B, HERE = a.B, a.HERE
REF = B / 'native266-wineserver-r1'
PRIO = B / 'native288-serverprio260'
OLD_N248 = str(B / 'native248-build-wine/prx')
EXPECT_PRX = '46edbb3349d9378a'
A2_IMPORTS = {'_umtx_op'}


def main():
    mode, out = sys.argv[1], Path(sys.argv[2]).resolve()
    assert mode in ('control', 'a2')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    receipt = json.loads((REF / 'receipt.json').read_text())
    commands = {c['name']: c['command'] for c in receipt['commands']}
    for p, h in receipt['inputs'].items():   # pinned inputs, as found now
        q = p.replace(OLD_N248, str(a.N248)).replace(str(B / 'native248-build-wine/build'), str(a.CWD))
        if Path(q).exists():
            assert a.sha(q) == h, q
    link = [x.replace(OLD_N248, str(a.N248)) for x in commands['candidate-link']]
    link[link.index(str(REF / 'fd.o'))] = str(PRIO / 'fd.o')
    link[link.index('-o') + 1] = str(out / 'candidate.elf')
    if mode == 'a2':
        base = out / 'a2-in'   # same ntdll inputs as a2_build.py (apply_a2 checks every anchor)
        base.mkdir()
        shutil.copy(a.RT / 'src/server.c', base / 'server.c')
        shutil.copy(a.CAND / 'spin-src/sync.c', base / 'sync.c')
        shutil.copy(a.CAND / 'spin-src/pw258_sync_spin.inc', base / 'pw258_sync_spin.inc')
        subprocess.run([sys.executable, '-I', str(HERE / 'apply_a2.py'), str(base),
                        str(B / 'native247-wine-source/server/event.c'), str(out / 'a2')], check=True)
        comp = list(commands['compile'])
        comp[comp.index('-o') + 1] = str(out / 'event.o')
        comp[comp.index(str(REF / 'server/fd.c'))] = str(out / 'a2/server/event.c')
        comp[1:1] = ['-I' + str(HERE / 'sdkfix'), '-iquote', str(out / 'a2/server'),
                     '-ffile-prefix-map=%s=%s' % (out / 'a2/server', B / 'native247-wine-source/server')]
        a.run(comp, out / 'event.log')
        # same flags on the UNMODIFIED event.c must give the admitted event.o code (proves the flags/env)
        ctl = list(comp)
        ctl[ctl.index(str(out / 'event.o'))] = str(out / 'event-control.o')
        ctl[ctl.index(str(out / 'a2/server/event.c'))] = str(B / 'native247-wine-source/server/event.c')
        a.run(ctl, out / 'event-control.log')
        admitted = a.CWD / 'server/event.o'
        secs = [ln.split(']', 1)[1].split()[0] for ln in
                subprocess.check_output(['llvm-readelf-18', '-S', '-W', str(admitted)], text=True).splitlines()
                if ']' in ln and ln.split(']', 1)[1].split()[:1] and
                ln.split(']', 1)[1].split()[0].startswith(('.text', '.rodata', '.data', '.rela.text', '.rela.data'))]
        assert len(secs) > 40, secs
        for sec in secs:
            x, y = (subprocess.run(['llvm-objcopy-18', '--dump-section', sec + '=/dev/stdout', str(o)],
                                   capture_output=True).stdout for o in (out / 'event-control.o', admitted))
            assert x == y, 'event.c control compile differs in ' + sec
        link[link.index('server/event.o')] = str(out / 'event.o')
    a.run(link, out / 'link.log')
    elf = out / 'candidate.elf'
    if mode == 'control':
        assert a.sha(elf) == a.sha(PRIO / 'candidate.elf'), 'link differs from serverprio260'
    a.clockfix(elf)
    conv = list(commands['convert'])
    conv[conv.index('-in') + 1] = str(elf)
    conv[conv.index('-out') + 1] = str(out / 'candidate.oelf')
    conv[conv.index('-lib') + 1] = str(out / 'wineserver.prx')
    conv = [x.replace(OLD_N248, str(a.N248)) for x in conv]
    a.run(['sh'] + conv if conv[0].endswith('.sh') else conv, out / 'convert.log', cwd=out)
    ref = a.undefined(PRIO / 'candidate.elf')
    res = {'mode': mode, 'prx_sha256': a.sha(out / 'wineserver.prx'),
           'prx_bytes': (out / 'wineserver.prx').stat().st_size,
           'new_imports': sorted(a.undefined(elf) - ref), 'dropped_imports': sorted(ref - a.undefined(elf))}
    res['prx_is_shipped_46edbb33'] = res['prx_sha256'].startswith(EXPECT_PRX)
    (out / 'manifest.json').write_text(json.dumps(res, indent=2) + '\n')
    print(json.dumps(res, indent=2))
    if mode == 'control':
        assert res['prx_is_shipped_46edbb33'], 'control does not reproduce 46edbb33'
    else:
        assert set(res['new_imports']) <= A2_IMPORTS and not res['dropped_imports'], res


if __name__ == '__main__':
    main()
