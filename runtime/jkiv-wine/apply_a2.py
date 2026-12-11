#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Apply jkiv-wine-2 A2 (blocking fast waits) to the sources of today's ntdll and wineserver.

  apply_a2.py NTDLL_SRC EVENT_C OUT
    NTDLL_SRC  dir with spin260's server.c, sync.c, pw258_sync_spin.inc (native288-spin260/src)
    EVENT_C    the wineserver's server/event.c (native247-wine-source/server/event.c)
    OUT        writes OUT/ntdll/{server.c,sync.c,pw258_sync_spin.inc,pw_fastwait.h,pw_fastwait_ntdll.inc}
               and OUT/server/{event.c,pw_fastwait.h}

Every edit has an exact anchor that must occur once; anything else refuses (exit 2). The inputs are not
changed. Default off: see pw_fastwait_ntdll.inc.
"""
import hashlib
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

NTDLL_SERVER = [
    ("static unsigned int server_try_shared_sync_inprocess(HANDLE handle, unsigned int operation, unsigned int count,",
     "static void pw_fw_signal_hook(struct pw_sync_word *cell, int manual_set); /* jkiv-wine-2 A2 */\n"
     "static unsigned int server_try_shared_sync_inprocess(HANDLE handle, unsigned int operation, unsigned int count,"),
    ("        if (previous) *previous = old;\n    }\n    return STATUS_SUCCESS;\n}",
     "        if (previous) *previous = old;\n"
     "        if (operation != PW_SYNC_RESET)\n"
     "            pw_fw_signal_hook(word, operation == PW_SYNC_SET && word->kind == PW_SYNC_MANUAL_EVENT);\n"
     "    }\n    return STATUS_SUCCESS;\n}"),
    ('#include "pw258_sync_spin.inc"\n',
     '#include "pw258_sync_spin.inc"\n#include "pw_fastwait_ntdll.inc" /* jkiv-wine-2 A2 */\n'),
    ('    fprintf(stderr, "wine-ps5: shared event/semaphore backend: %s\\n", shared_sync_backend ? "on" : "off");\n',
     '    fprintf(stderr, "wine-ps5: shared event/semaphore backend: %s\\n", shared_sync_backend ? "on" : "off");\n'
     '    pw_fw_init(); /* jkiv-wine-2 A2, default off */\n'),
]

PROTO = ("extern unsigned int server_fast_wait(DWORD count, const HANDLE *handles, const LARGE_INTEGER *timeout,\n"
         "                                     LARGE_INTEGER *remaining, const LARGE_INTEGER **server_timeout);\n")

NTDLL_SYNC = [
    # WaitForSingleObject: after the existing try + spin, before the fast mutex and the server wait
    ("    if (!alertable && (ret = server_try_fast_mutex( handle, 0, timeout, NULL )) != STATUS_NOT_IMPLEMENTED)\n"
     "        return ret;\n\n    if (alertable) flags |= SELECT_ALERTABLE;\n    select_op.wait.op = SELECT_WAIT;\n"
     "    select_op.wait.handles[0] = wine_server_obj_handle( handle );",
     "    if (!alertable)\n    {\n        /* jkiv-wine-2 A2: sleep in user space on a shared event/semaphore (default off) */\n"
     "        " + PROTO.replace("\n                                     ", "\n                                             ") +
     "        if ((ret = server_fast_wait( 1, &handle, timeout, &fw_rest, &timeout )) != STATUS_NOT_IMPLEMENTED)\n"
     "            return ret;\n    }\n\n"
     "    if (!alertable && (ret = server_try_fast_mutex( handle, 0, timeout, NULL )) != STATUS_NOT_IMPLEMENTED)\n"
     "        return ret;\n\n    if (alertable) flags |= SELECT_ALERTABLE;\n    select_op.wait.op = SELECT_WAIT;\n"
     "    select_op.wait.handles[0] = wine_server_obj_handle( handle );"),
    ("NTSTATUS WINAPI NtWaitForSingleObject( HANDLE handle, BOOLEAN alertable, const LARGE_INTEGER *timeout )\n{\n"
     "    union select_op select_op;\n",
     "NTSTATUS WINAPI NtWaitForSingleObject( HANDLE handle, BOOLEAN alertable, const LARGE_INTEGER *timeout )\n{\n"
     "    union select_op select_op;\n    LARGE_INTEGER fw_rest;\n"),
    # WaitForMultipleObjects(WaitAny) over shared objects only; WaitAll stays in the server
    ("    if (alertable) flags |= SELECT_ALERTABLE;\n    select_op.wait.op = type == WaitAll ? SELECT_WAIT_ALL : SELECT_WAIT;\n",
     "    if (!alertable && type == WaitAny)\n    {\n        /* jkiv-wine-2 A2 (default off) */\n"
     "        " + PROTO.replace("\n                                     ", "\n                                             ") +
     "        if ((ret = server_fast_wait( count, handles, timeout, &fw_rest, &timeout )) != STATUS_NOT_IMPLEMENTED)\n"
     "        {\n            TRACE( \"-> %#x\\n\", ret );\n            return ret;\n        }\n    }\n\n"
     "    if (alertable) flags |= SELECT_ALERTABLE;\n    select_op.wait.op = type == WaitAll ? SELECT_WAIT_ALL : SELECT_WAIT;\n"),
    ("NTSTATUS WINAPI NtWaitForMultipleObjects( DWORD count, const HANDLE *handles, WAIT_TYPE type,\n"
     "                                          BOOLEAN alertable, const LARGE_INTEGER *timeout )\n{\n"
     "    union select_op select_op;\n",
     "NTSTATUS WINAPI NtWaitForMultipleObjects( DWORD count, const HANDLE *handles, WAIT_TYPE type,\n"
     "                                          BOOLEAN alertable, const LARGE_INTEGER *timeout )\n{\n"
     "    union select_op select_op;\n    LARGE_INTEGER fw_rest;\n"),
]

SERVER_WAKE = '''
/* jkiv-wine-2 A2: wake user-space sleepers (ntdll pw_fastwait_ntdll.inc) when the server takes the word
 * (freeze) or hands it back (publish). With no sleeper this is a fence and a load. */
extern int _umtx_op(void *obj, int op, unsigned long val, void *uaddr, void *uaddr2);
#define PW_FW_OS_WAKE(a) _umtx_op((a), 3 /* UMTX_OP_WAKE, as ntdll */, 0x7fffffff, NULL, NULL)
#define PW_FW_OS_WAIT(a, v, r) ((void)(a), (void)(v), (void)(r)) /* the server never sleeps here */
#define PW_FW_NOW() ((int64_t)0)
#include "pw_fastwait.h"
'''

SERVER_EVENT = [
    ("#ifdef WINE_INPROCESS_SERVER\n/* All metadata/list/callback operations are under the server lock.",
     "#ifdef WINE_INPROCESS_SERVER" + SERVER_WAKE + "/* All metadata/list/callback operations are under the server lock."),
    ("    if (pw_sync_word_freeze(&cell->word, &snapshot))\n        cell->adopt_value(cell->sync, snapshot);\n",
     "    if (pw_sync_word_freeze(&cell->word, &snapshot))\n        cell->adopt_value(cell->sync, snapshot);\n"
     "    pw_fw_wake(&cell->word); /* jkiv-wine-2 A2: sleepers must leave for the server */\n"),
    ("        pw_sync_word_publish(&cell->word, cell->read_value(cell->sync));\n",
     "        if (pw_sync_word_publish(&cell->word, cell->read_value(cell->sync)))\n"
     "            pw_fw_wake(&cell->word); /* jkiv-wine-2 A2: a published value may satisfy a sleeper */\n"),
]


def edit(text, edits, name):
    for old, new in edits:
        n = text.count(old)
        if n != 1:
            raise SystemExit("apply_a2: REFUSED: anchor found %d times in %s: %r" % (n, name, old[:70]))
        text = text.replace(old, new)
    return text


def sha8(path):
    return hashlib.sha256(open(path, "rb").read()).hexdigest()[:8]


def main(argv):
    if len(argv) != 4:
        raise SystemExit(__doc__)
    src, event_c, out = argv[1:]
    nd, sd = os.path.join(out, "ntdll"), os.path.join(out, "server")
    os.makedirs(nd, exist_ok=True)
    os.makedirs(sd, exist_ok=True)
    jobs = [(os.path.join(src, "server.c"), os.path.join(nd, "server.c"), NTDLL_SERVER),
            (os.path.join(src, "sync.c"), os.path.join(nd, "sync.c"), NTDLL_SYNC),
            (event_c, os.path.join(sd, "event.c"), SERVER_EVENT)]
    for inp, outp, edits in jobs:
        text = edit(open(inp, encoding="utf-8").read(), edits, inp)
        with open(outp, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        print("%s %s -> %s %s" % (sha8(inp), os.path.basename(inp), sha8(outp), outp))
    shutil.copy(os.path.join(src, "pw258_sync_spin.inc"), nd)
    for f in ("pw_fastwait.h", "pw_fastwait_ntdll.inc"):
        shutil.copy(os.path.join(HERE, f), nd)
    shutil.copy(os.path.join(HERE, "pw_fastwait.h"), sd)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
