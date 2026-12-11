#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Build an engine set folder: copy the component files, write engine.ini with their sha256.

make_engine_set.py <set template dir> <out dir> name=src [name=src ...]
The template dir holds engine.ini.in (+ text files such as profile bases); every
@SHA:<file>@ in engine.ini.in is replaced with the sha256 of <out dir>/<file>.
"""
import hashlib, pathlib, re, shutil, sys

def sha(p):
    return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()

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
