#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Build an engine set folder: copy the component files, write engine.ini with their sha256.

make_engine_set.py <set template dir> <out dir> name=src [name=src ...]
The template dir holds engine.ini.in (+ text files such as profile bases); every
@SHA:<file>@ in engine.ini.in is replaced with the sha256 of <out dir>/<file>.
"""
import hashlib, os, pathlib, re, shutil, sys

def sha(p):
    return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()

# third-party binaries the set ships as they are: only this exact file goes in (JK_TEST_UNPINNED=1: host tests'
# stand-ins). xlive.dll = Ultimate ASI Loader (ThirteenAG, MIT; export IsUltimateASILoader), 2,352,128 bytes.
PINNED = {
    'xlive.dll': 'f8a9852c0a26e356b095661f6b85079f6f95098558f5c3453d9a96fc8cceb28e',
    # XLivelessAddon (ThirteenAG; no licence text published, shipped by the owner's decision 2026-12-18) and the
    # stock ini of the VCANGE 7.0.1 pack (401 bytes, no personal data)
    'XLivelessAddon.asi': '97a750dad9129fbd37233bdf0e5f574098f90776ebb00c68214d2f87084f891d',
    'XLivelessAddon.ini': 'f4bf6e406b551dc8970fe9b54460eb1f1edb3d77727b8246ecf953d37e0085c4',
}

def main(argv):
    if len(argv) < 3:
        print(__doc__); return 2
    tpl, out = pathlib.Path(argv[1]), pathlib.Path(argv[2])
    out.mkdir(parents=True, exist_ok=True)
    for f in tpl.iterdir():
        if f.is_file() and f.name != 'engine.ini.in':
            shutil.copyfile(f, out / f.name)
    for arg in argv[3:]:
        name, src = arg.split('=', 1)
        shutil.copyfile(src, out / name)
    for name, want in PINNED.items():
        p = out / name
        if p.is_file() and sha(p) != want and os.environ.get('JK_TEST_UNPINNED') != '1':
            raise SystemExit(f'{name} is {sha(p)[:16]}, want {want[:16]} (pinned)')
    text = (tpl / 'engine.ini.in').read_text(encoding='utf-8')
    def rep(m):
        p = out / m.group(1)
        if not p.is_file():
            raise SystemExit(f'missing component file {p}')
        return sha(p)
    text = re.sub(r'@SHA:([^@]+)@', rep, text)
    # the shipped engine.ini carries no comments (source notes stay in the repo's engine.ini.in)
    lines = []
    for ln in text.split('\n'):
        if ln.lstrip().startswith((';', '#')):
            continue
        ln = ln.split(' ;', 1)[0].rstrip()
        if ln or (lines and lines[-1]):
            lines.append(ln)
    text = '\n'.join(lines).strip('\n') + '\n'
    (out / 'engine.ini').write_text(text, encoding='utf-8', newline='\n')
    print(f'engine set {out}: ok')
    return 0

if __name__ == '__main__':
    sys.exit(main(sys.argv))
