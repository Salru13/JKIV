#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Structural check of the A2 integration (run in WSL): apply_a2.py into a temp dir, then assert
  - every server_fast_wait call is guarded by !alertable (alertable waits stay in the server);
  - the WaitForMultipleObjects call also needs type == WaitAny (WaitAll stays in the server);
  - exactly 2 call sites (WaitForSingleObject, WaitForMultipleObjects), none in SignalAndWait/keyed events;
  - the wake hook skips ResetEvent, and pw_fw_init runs once after the backend is chosen;
  - server_fast_wait refuses when off, on a zero timeout and for >64 handles; a mutex (no shared cell) is
    refused by pw_fw_cell (the server keeps mutexes, incl. abandoned).
  check_a2_gating.py NTDLL_SRC EVENT_C
"""
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def fail(msg):
    print("FAIL", msg)
    sys.exit(1)


def main(argv):
    src, event_c = argv[1:3]
    out = tempfile.mkdtemp()
    subprocess.run([sys.executable, "-I", os.path.join(HERE, "apply_a2.py"), src, event_c, out], check=True,
                   capture_output=True)
    sync = open(os.path.join(out, "ntdll", "sync.c")).read()
    calls = [m.start() for m in re.finditer(r"server_fast_wait\( ", sync)]
    if len(calls) != 2:
        fail("expected 2 call sites, got %d" % len(calls))
    for at in calls:
        fn = sync.rfind("NTSTATUS WINAPI ", 0, at)
        name = sync[fn:sync.index("(", fn)].split()[-1]
        guard = sync.rfind("if (!alertable", 0, at)
        if guard < fn or at - guard > 600:
            fail("%s: call not guarded by !alertable" % name)
        if name == "NtWaitForMultipleObjects" and "type == WaitAny" not in sync[guard:at]:
            fail("WaitForMultipleObjects call not limited to WaitAny")
        if name not in ("NtWaitForSingleObject", "NtWaitForMultipleObjects"):
            fail("unexpected call site in %s" % name)
    server = open(os.path.join(out, "ntdll", "server.c")).read()
    if "if (operation != PW_SYNC_RESET)\n            pw_fw_signal_hook(" not in server:
        fail("wake hook must skip ResetEvent")
    if server.count("pw_fw_init();") != 1:
        fail("pw_fw_init must be called once")
    inc = open(os.path.join(out, "ntdll", "pw_fastwait_ntdll.inc")).read()
    body = inc[inc.index("unsigned int server_fast_wait("):]
    for need in ("if (!pw_fw_on || !count || count > 64) return STATUS_NOT_IMPLEMENTED;",
                 "if (timeout && !timeout->QuadPart) return STATUS_NOT_IMPLEMENTED;",
                 "if (!(cells[i] = pw_fw_cell(handles[i]))) return STATUS_NOT_IMPLEMENTED;"):
        if need not in body:
            fail("server_fast_wait guard missing: " + need)
    if "!(value & PW_SYNC_SLOT_SYNCHRONIZE)) return NULL;" not in inc:
        fail("pw_fw_cell must refuse handles without SYNCHRONIZE / without a shared cell")
    ev = open(os.path.join(out, "server", "event.c")).read()
    if ev.count("pw_fw_wake(&cell->word);") != 2:
        fail("server must wake on freeze and on publish")
    print("A2 gating OK: alertable -> server, WaitAll -> server, 2 call sites, reset no wake, server wakes x2")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
