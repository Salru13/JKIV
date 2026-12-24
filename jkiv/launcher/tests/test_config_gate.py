#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
# Copyright 2026 XxXJoker13XxX and contributors
"""The config gate (jkiv/tools/config_gate.py): this launcher passes, and one wrong value or one missing file does not."""
import os, shutil, subprocess, sys, tempfile

JKIV = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GATE = os.path.join(JKIV, "tools", "config_gate.py")
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(GATE))
import config_gate

ev = config_gate.find_evidence()
if not ev:
    print("test_config_gate: SKIPPED, no measured setup here (set JK_MAIN_REPO)")
    sys.exit(0)


def run(*more):
    r = subprocess.run([sys.executable, "-I", GATE, *more], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return r.returncode, r.stdout


fails = 0


def check(ok, what, out):
    global fails
    if not ok:
        fails += 1
        print("FAIL " + what + "\n" + out)


rc, out = run("--evidence", ev)
check(rc == 0 and "config gate: OK" in out, "this launcher passes", out)
with tempfile.TemporaryDirectory() as t:
    e2 = os.path.join(t, "vcange")
    for d in ("live-ini", "pack-top"):
        shutil.copytree(os.path.join(ev, d), os.path.join(e2, d))
    # a pack value nobody measured, and the measured GTA IV loader ini with another save folder
    p = os.path.join(e2, "pack-top", "ZolikaPatch.ini")
    s = open(p, newline="").read()
    assert "FastLoading=1" in s
    open(p, "w", newline="").write(s.replace("FastLoading=1", "FastLoading=0"))
    rc, out = run("--evidence", e2)
    check(rc == 1 and "options.fastloading: the player gets 0, measured 1" in out and "1 not allowed" in out, "a changed pack value fails", out)
    open(p, "w", newline="").write(s)
    # the measured setup says something else than an allowed line: the old excuse does not hold any more
    p = os.path.join(e2, "live-ini", "IVTweaker.ini")
    s = open(p, newline="").read()
    open(p, "w", newline="").write(s.replace("MaxGameHeap=400000", "MaxGameHeap=500000"))
    rc, out = run("--evidence", e2)
    check(rc == 1 and "limitadjuster.maxgameheap: the player gets 600000, measured 500000" in out, "an allowed line holds for its two values only", out)
print("test_config_gate: %s" % ("FAILED" if fails else "ok"))
sys.exit(1 if fails else 0)
