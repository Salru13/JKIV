"""JKIV prod client check: foreign names / dev words in the strings, PE imports + exports against a reference.

  python tools/jkiv_rt/client_prodscan.py NEW.dll [--ref evidence/clients/d3d9-e0828479.dll] [--allow WORD=REASON ...]

strings = runs of >= 4 printable ASCII bytes over the whole file (as `strings -a`). Fails (exit 1) when
  - a string matches blur|nfs|jk4|jkflow|prospero|/home/|codex (case-insensitive) and is not an --allow'ed exact string;
  - a DXVK_PS4_* name is outside the JKIV client allowlist plus the names of the unchanged DXVK objects (--names-ok);
  - the PE has a COFF symbol table;
  - imports (dll!name, by ordinal as dll!#n) or exports (name, ordinal) differ from the reference.
Needs pefile (pip).
"""
import argparse
import hashlib
import re
import sys

import pefile

PAT = re.compile(r"blur|nfs|jk4|jkflow|prospero|/home/|codex", re.I)


def strings(b, n=4):
    return [m.group().decode("ascii") for m in re.finditer(rb"[\x20-\x7e]{%d,}" % n, b)]


def imports(pe):
    out = set()
    for d in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
        for i in d.imports:
            out.add("%s!%s" % (d.dll.decode().lower(), i.name.decode() if i.name else "#%d" % i.ordinal))
    return out


def exports(pe):
    e = getattr(pe, "DIRECTORY_ENTRY_EXPORT", None)
    return {((s.name or b"").decode(), s.ordinal) for s in e.symbols} if e else set()


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("dll")
    ap.add_argument("--ref", default="evidence/clients/d3d9-e0828479.dll")
    ap.add_argument("--allow", action="append", default=[], help="exact string that may match (STRING=REASON)")
    ap.add_argument("--names-ok", default="", help="comma list of extra DXVK_PS4_* names allowed")
    a = ap.parse_args(argv)
    b = open(a.dll, "rb").read()
    print("file %s sha256 %s bytes %d" % (a.dll, hashlib.sha256(b).hexdigest(), len(b)))
    allow = dict(x.split("=", 1) for x in a.allow)
    bad = 0
    hits = [s for s in strings(b) if PAT.search(s)]
    print("pattern hits: %d" % len(hits))
    for s in hits:
        tag = "ALLOWED (%s)" % allow[s] if s in allow else "FAIL"
        bad += s not in allow
        print("  %s %r" % (tag, s))
    keep = {"DXVK_PS4_NATIVE", "DXVK_PS4_NATIVE_DEFAULT", "DXVK_PS4_NATIVE_ENC_WORKER", "DXVK_PS4_NATIVE_FX_WORKER",
            "DXVK_PS4_NATIVE_PRESENT_ASYNC", "DXVK_PS4_NATIVE_ENC_SPLIT", "DXVK_PS4_NATIVE_FX_DEDUPE",
            "DXVK_PS4_NATIVE_FX_BATCH", "DXVK_PS4_NATIVE_PIN_STAMP", "DXVK_PS4_NATIVE_FX_LITE",
            "DXVK_PS4_NATIVE_FX_BRACKET_LITE", "DXVK_PS4_NATIVE_WAIT_SLEEP_US", "DXVK_PS4_NATIVE_BUFDROP",
            "DXVK_PS4_NATIVE_DEADLATCH", "DXVK_PS4_NATIVE_BUFVA", "DXVK_PS4_NATIVE_RING_MIB",
            "DXVK_PS4_NATIVE_PRESENT_BYPASS", "DXVK_PS4_NATIVE_VP_SHADOW", "DXVK_PS4_NATIVE_DEDUPE",
            "DXVK_PS4_RACE_LOCK", "DXVK_PS4_FPS_HUD", "DXVK_PS4_SERVER_ENV"} | set(filter(None, a.names_ok.split(",")))
    names = sorted(set(re.findall(r"DXVK_PS4_[A-Z0-9_]*[A-Z0-9]", "\n".join(strings(b)))))
    extra = [n for n in names if n not in keep]
    print("DXVK_PS4_* names: %s" % names)
    if extra:
        bad += 1
        print("  FAIL names outside the allowlist: %s" % extra)
    pe = pefile.PE(data=b)
    if pe.FILE_HEADER.NumberOfSymbols:
        bad += 1
        print("  FAIL COFF symbol table present (%d symbols)" % pe.FILE_HEADER.NumberOfSymbols)
    else:
        print("COFF symbols: 0 (PointerToSymbolTable 0x%x: section-name string table only)" % pe.FILE_HEADER.PointerToSymbolTable
              if pe.FILE_HEADER.PointerToSymbolTable else "COFF symbol table: none")
    if a.ref:
        rpe = pefile.PE(a.ref)
        ni, ri = imports(pe), imports(rpe)
        ne, re_ = exports(pe), exports(rpe)
        print("imports: %d (ref %d), only new: %s, only ref: %s" % (len(ni), len(ri), sorted(ni - ri), sorted(ri - ni)))
        print("exports: %d (ref %d), only new: %s, only ref: %s" % (len(ne), len(re_), sorted(ne - re_), sorted(re_ - ne)))
        if ni != ri or ne != re_:
            bad += 1
            print("  FAIL imports/exports differ from %s" % a.ref)
    print("RESULT %s (%d findings)" % ("PASS" if not bad else "FAIL", bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
