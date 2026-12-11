#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Draft the prodcheck allowlist of a staged JKIV package, for review (never applied unread).

  draft_prodcheck_allow.py PRODCHECK LIST THIRD_PARTY_MODULES... > draft.txt

- tree rows: the Wine runtime (win/*), the Wine prefix seed (jkiv-files/seed/*) and the third-party runtime PRX
  modules named on the command line (sce_module/<name>): name/dev/profile rules skipped, secret rules still run.
- okin rows: every whole string (binary) or line (text) of OUR files that trips a name/dev rule, bound to the file's
  sha256: the lead's 1.00 ruling (upstream/functional strings: Blur.exe compares, DXVK regexes, inert knob names).
- the secret findings are listed as comments only: each needs a reviewed okmatch row or a fix.
"""
import hashlib
import importlib.util
import os
import sys


def main(argv):
    spec = importlib.util.spec_from_file_location("pc", argv[1])
    pc = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(pc)
    third = {f"sce_module/{m}" for m in argv[3:]}
    print("# JKIV 1.00 prodcheck allowlist (tools/jkiv_prodcheck.py --allow), drafted by draft_prodcheck_allow.py")
    print("tree win/* Wine runtime (third party, LGPL; build paths scrubbed)")
    print("tree jkiv-files/seed/* Wine prefix seed: Wine's own files and registry")
    for t in sorted(third):
        print(f"tree {t} runtime module (third party)")
    secrets = set()
    for line in open(argv[2], encoding="utf-8"):
        rel, src = line.rstrip("\n").split("\t", 1)
        data = open(src, "rb").read()
        sha = hashlib.sha256(data).hexdigest()
        third_party = rel.startswith(("win/", "jkiv-files/seed/")) or rel in third
        name = os.path.basename(rel)
        if pc.is_binary(data) and os.path.splitext(name)[1].lower() not in pc.TEXT_EXT:
            lines = pc.binary_strings(data)
        else:
            text = data.decode("utf-8", errors="replace")
            lines = text.splitlines()
            if not third_party and list(pc.check_profile(rel, text)):
                print(f"sha256 {sha} {rel}: launcher template, winedebug is filled in at PLAY (-all with logs off)")
        seen = set()
        for s in lines:
            for label, m in pc.scan_line(s, pc.SECRET_RE, ip=True):
                secrets.add((m, label, rel if not third_party else rel.split("/")[0] + "/..."))
            if third_party:
                continue
            st = s.strip()
            if st in seen or not (pc.scan_line(s, pc.NAME_RE) or pc.scan_line(s, pc.DEV_RE)):
                continue
            seen.add(st)
            print(f"okin {sha} {st}")
    for m, label, where in sorted(secrets):
        print(f"# secret {label}: {m!r} in {where}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
