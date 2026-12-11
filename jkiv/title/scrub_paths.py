#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Equal-length swap of build-host home paths in everything the PKG ships (prodcheck: no personal data).

  scrub_paths.py list LIST OUTDIR FSELF   LIST = make_pkg's files.tsv (<path in pkg>\\t<source>): each source holding
                                          a home path is written swapped to OUTDIR/<path> and LIST points there
  scrub_paths.py tree DIR FSELF           DIR = a hardlinked copy of a tree: each file holding a home path is replaced
                                          by a new swapped file (os.replace, so the link's original stays as is)
  scrub_paths.py check LIST               exit 1 if any listed source still holds a home path (prints them)

A home path is /home/<name> (also \\home\\<name> and \\\\home\\\\<name>, ASCII or UTF-16LE). Every <name> except
the public CI one (runner) becomes 'jkivbd' cut or padded with x to the same length, so offsets and sizes stay.
Fake-signed SELF/PRX files (4F 15 3D 1D) go through FSELF (tools/jkiv_rt/fself_strswap.py, the jkiv-wine tool: it
refuses signed files and unsafe hits); every other file gets a plain byte swap. One line per changed file.
"""
import hashlib
import os
import re
import subprocess
import sys

SELF_MAGIC = b"\x4f\x15\x3d\x1d"
KEEP = {"runner", "jkivbd"}
SEPS = ("/", "\\", "\\\\")
NAME_A = re.compile(rb"(?:/|\\{1,2})home(?:/|\\{1,2})([a-z0-9_.\-]+)", re.I)
NAME_W = re.compile(rb"(?:/\x00|(?:\\\x00){1,2})h\x00o\x00m\x00e\x00(?:/\x00|(?:\\\x00){1,2})((?:[a-zA-Z0-9_.\-]\x00)+)")


def neutral(name):
    return ("jkivbd" + "x" * len(name))[:len(name)]


def names_in(data):
    found = {m.group(1).decode() for m in NAME_A.finditer(data)}
    found |= {m.group(1).decode("utf-16-le") for m in NAME_W.finditer(data)}
    return sorted(n for n in found if n.lower() not in KEEP and n != neutral(n))


def pairs_for(name):
    out = []
    for sep in SEPS:
        o, n = f"{sep}home{sep}{name}", f"{sep}home{sep}{neutral(name)}"
        for enc in ("ascii", "utf-16-le"):
            out.append((o.encode(enc), n.encode(enc)))
    return out


def swapped(src, dst, fself):
    """Write src with every home name neutralised to dst; returns the hit count (0 = nothing written)."""
    data = open(src, "rb").read()
    names = names_in(data)
    if not names:
        return 0
    pairs = [p for n in names for p in pairs_for(n)]
    hits = sum(data.count(o) for o, _ in pairs)
    tmp = dst + ".scrub-tmp"
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if data[:4] == SELF_MAGIC:
        plain = sum(data.count(f"/home/{n}".encode()) for n in names)
        if plain != hits:
            raise SystemExit(f"scrub: {src} (SELF) holds a home path in a form fself_strswap does not patch")
        cmd = [sys.executable, "-I", fself, src, tmp]
        for n in names:
            cmd += ["--map", f"/home/{n}=/home/{neutral(n)}"]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            r = subprocess.run(cmd + ["--allow-inner"], capture_output=True, text=True)
        if r.returncode != 0:
            raise SystemExit(f"scrub: fself_strswap refused {src}: {r.stdout}{r.stderr}")
    else:
        out = data
        for o, n in pairs:
            out = out.replace(o, n)
        with open(tmp, "wb") as f:
            f.write(out)
    fixed = open(tmp, "rb").read()
    if names_in(fixed) or len(fixed) != len(data):
        raise SystemExit(f"scrub: {src} still holds a home path or changed size")
    os.replace(tmp, dst)
    print(f"   scrub {hits:4d} {hashlib.sha256(data).hexdigest()[:8]} -> "
          f"{hashlib.sha256(fixed).hexdigest()[:8]} {os.path.basename(src)} ({len(names)} names)")
    return hits


def rows(lst):
    for line in open(lst, encoding="utf-8"):
        rel, src = line.rstrip("\n").split("\t", 1)
        yield rel, src


def main(argv):
    mode = argv[1] if len(argv) > 1 else ""
    n = 0
    if mode == "list" and len(argv) == 5:
        lst, outdir, fself = argv[2:]
        out = []
        for rel, src in rows(lst):
            dst = os.path.join(outdir, rel)
            if swapped(src, dst, fself):
                src, n = dst, n + 1
            out.append(f"{rel}\t{src}\n")
        with open(lst, "w", encoding="utf-8") as f:
            f.writelines(out)
    elif mode == "tree" and len(argv) == 4:
        root, fself = argv[2:]
        for d, _, files in os.walk(root):
            for name in files:
                p = os.path.join(d, name)
                if not os.path.islink(p) and swapped(p, p, fself):
                    n += 1
    elif mode == "check" and len(argv) == 3:
        for rel, src in rows(argv[2]):
            if names_in(open(src, "rb").read()):
                print(f"   home path left in {rel}")
                n += 1
        print(f"   home-path check: {n} files")
        return 1 if n else 0
    else:
        raise SystemExit(__doc__)
    print(f"   scrubbed {n} files")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
