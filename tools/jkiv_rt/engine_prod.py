"""JKIV prod variants of the engine server PRX and client d3d9.dll (launcher gaps E2/E4, docs/launcher/JKIV-design.md).

  engine_prod.py IN OUT [--receipt R.json] [--drop-symtab] [--any]

Code stays byte-identical: only whole NUL-terminated strings are rewritten, each to a string of the same length
(server: fake-signed SELF, any file-backed segment, checks of fself_strswap.py; client: PE .rdata/.data only).
Every candidate string is passed through rewrite():
  1. dev knob names DXVK_PS4_<..dev word..> (the prod checker's list: DIAG, AUTOTEST, FRAME_LOG, CENSUS, GRAB, ...)
     -> a dead name DXVK_PS4_Q<hex> of the same length (the knob can no longer be set: the dev feature stays off,
     as in the JKFLOW_PRODUCT build). The same name gets the same dead name everywhere (messages included).
  2. paths, most specific first:
       /data/JkVice/engine/dxn_switch.txt -> /data/JKIV/System/engine/flags.txt   (E2: the server's switch file)
       /data/JkVice/engine                -> /data/JKIV/System//                   (state/pipeline cache fallback dir)
       /data/blurdev                      -> /dev/null/off                         (bench dev root: grabs, typein,
                                                                                    autopad, hang watch, dev conf)
       blur_logs.on -> jkiv_logs.on, grab.req -> grab.off                          (inside those dead paths)
       orbis-compat env files -> /dev/null/<name>, /data/orbis-compat/ -> /data/JKIV/ocompat/ (same map as the
       jkiv-wine runtime set, tools/jkiv_rt/build_runtime_set.py)
  3. tags: NFS_BENCH -> SPD_TRIAL, BLUR_ -> JKIV_ (log tags; env BLUR_LOGS/BLUR_LOG_DIR become JKIV_LOGS/JKIV_LOG_DIR),
     NFS_ -> SPD_ (speed.exe-only tags/knobs).
Not touched: mangled symbol names, /app0/Blur.exe (the server's exe identity, compared in code), dxn_arm.txt (native
arm file), upstream DXVK app-profile regexes, DXVK_PS4_FPS_HUD / DXVK_PS4_LOG_DIR / DXVK_PS4_LOGS (launcher switches).
--drop-symtab (PE only): clears PointerToSymbolTable/NumberOfSymbols and cuts the COFF symbol + string table at the
file end (not part of the mapped image).
A non-zero PE header CheckSum is recomputed (header field only; Wine does not check it for a DLL).
--any: accept an input that is not pinned (tests)."""
import argparse
import hashlib
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fself_strswap as fs  # noqa: E402

PINS = {"9c84b500": "server VC scf (diet scfast)", "2a8cf523": "server VC dskip (scf + dskip)",
        "8b6ab5d1": "client d3d9.dll (PRESENT_BYPASS, VP_SHADOW, DEDUPE)"}

DEV_WORDS = ("FRAME_LOG", "AUTOTEST", "DIAG", "CENSUS", "WAITPROF", "MAIN_SAMPLE", "HANG_WATCH", "PAD_RECORD",
             "PAD_REPLAY", "GRAB", "CAMLOG", "FEELLOG", "STREAMCENSUS", "BENCH", "ROUTE", "TYPEIN")
KEEP = {"DXVK_PS4_FPS_HUD", "DXVK_PS4_LOG_DIR", "DXVK_PS4_LOGS"}
KNOB = re.compile(r"DXVK_PS4_[A-Z0-9_]+")
DEV = re.compile("|".join(DEV_WORDS))


def disabled(old):
    """Equal-length /dev/null path keeping the file name's end (same rule as build_runtime_set.disabled)."""
    tail = old.rsplit("/", 1)[1].replace("-env.txt", ".env").replace("-", ".")
    room = len(old) - len("/dev/null/")
    new = "/dev/null/" + (tail[-room:] if len(tail) >= room else "x" * (room - len(tail)) + tail)
    assert len(new) == len(old), (old, new)
    return new


ENV_FILES = ["/data/orbis-env.txt", "/data/retroarch-env.txt", "/data/retroarch-glcore-env.txt",
             "/data/tempest-env.txt", "/data/Pc/Blur/async-capture.bin"]
PATHS = ([("/data/JkVice/engine/dxn_switch.txt", "/data/JKIV/System/engine/flags.txt"),
          ("/data/JkVice/engine", "/data/JKIV/System//"),
          ("/data/blurdev", "/dev/null/off"),
          ("blur_logs.on", "jkiv_logs.on"),
          ("grab.req", "grab.off")]
         + [(o, disabled(o)) for o in ENV_FILES]
         + [("/data/orbis-compat/", "/data/JKIV/ocompat/")])
TAGS = [("NFS_BENCH", "SPD_TRIAL"), ("BLUR_", "JKIV_"), ("NFS_", "SPD_")]
for _o, _n in PATHS + TAGS:
    assert len(_o) == len(_n), (_o, _n)
# must not be left anywhere in the output (outside the PE symbol table, which --drop-symtab removes)
MUST_GO = ("/data/JkVice", "/data/blurdev", "dxn_switch")


def dead(name):
    room = len(name) - len("DXVK_PS4_Q")
    return "DXVK_PS4_Q" + hashlib.sha1(name.encode()).hexdigest().upper()[:room]


def rewrite(s):
    if s.startswith("_Z") or s.startswith("__Z"):
        return s
    s = KNOB.sub(lambda m: m.group() if m.group() in KEEP or not DEV.search(m.group()[9:]) else dead(m.group()), s)
    for o, n in PATHS + TAGS:
        s = s.replace(o, n)
    return s


def pe_regions(b):
    pe = struct.unpack_from("<I", b, 0x3c)[0]
    if b[pe:pe + 4] != b"PE\0\0":
        raise fs.Refuse("not a PE file")
    n, so = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
    out, o = [], pe + 24 + so
    for _ in range(n):
        name = b[o:o + 8].rstrip(b"\0")
        rs, rp = struct.unpack_from("<II", b, o + 16)
        if name in (b".rdata", b".data") and rs:
            out.append((rp, rp + rs, name.decode()))
        o += 40
    return out


def self_regions(b):
    ents = fs.entries(b)
    fs.check_fake(b, ents)
    return [(e["offset"], e["offset"] + e["filesz"], "seg%d" % e["segment"]) for e in ents if e["blocks"]]


STR = re.compile(rb"(?<=\x00)[\x09\x0a\x0d\x20-\x7e]+(?=\x00)")


def cut_symtab(b):
    pe = struct.unpack_from("<I", b, 0x3c)[0]
    ptr = struct.unpack_from("<I", b, pe + 12)[0]
    if not ptr:
        return b
    n, so = struct.unpack_from("<H", b, pe + 6)[0], struct.unpack_from("<H", b, pe + 20)[0]
    o, end = pe + 24 + so, 0
    for _ in range(n):
        rs, rp = struct.unpack_from("<II", b, o + 16)
        end = max(end, rp + rs)
        o += 40
    if ptr < end:
        raise fs.Refuse("symbol table at 0x%x lies inside section data (ends 0x%x)" % (ptr, end))
    nsym = struct.unpack_from("<I", b, pe + 16)[0]
    st = ptr + 18 * nsym
    # long section names ("/N") live in the string table: keep a string table with only those names
    out = bytearray(b[:ptr])
    table = bytearray(4)
    o = pe + 24 + so
    for _ in range(n):
        name = bytes(out[o:o + 8]).rstrip(b"\0")
        if name.startswith(b"/"):
            old = st + int(name[1:])
            full = b[old:b.index(b"\0", old)]
            new = b"/%d" % len(table)
            if len(new) > 8:
                raise fs.Refuse("section name offset too long")
            out[o:o + 8] = new.ljust(8, b"\0")
            table += full + b"\0"
        o += 40
    struct.pack_into("<I", table, 0, len(table))
    struct.pack_into("<I", out, pe + 16, 0)   # no symbols; the string table starts at PointerToSymbolTable
    if len(table) == 4:
        struct.pack_into("<I", out, pe + 12, 0)
        return bytes(out)
    return bytes(out + table)


def pe_checksum(b):
    """The PE image checksum (IMAGEHLP CheckSumMappedFile): 16-bit one's-complement sum without the field + length."""
    pe = struct.unpack_from("<I", b, 0x3c)[0]
    at = pe + 24 + 64
    d = b[:at] + bytes(4) + b[at + 4:]
    if len(d) % 2:
        d += bytes(1)
    total = sum(struct.unpack("<%dH" % (len(d) // 2), d))
    while total >> 16:
        total = (total & 0xffff) + (total >> 16)
    return (total + len(b)) & 0xffffffff


def prod_bytes(b, drop_symtab=False):
    is_self = b[:4] == fs.MAGIC
    if not is_self and b[:2] != b"MZ":
        raise fs.Refuse("neither a SELF nor a PE file")
    regions = self_regions(b) if is_self else pe_regions(b)
    for t in MUST_GO + ("BLUR_",):
        if t.encode("utf-16-le") in b:
            raise fs.Refuse("UTF-16 copy of %r present" % t)
    out = bytearray(b)
    edits = []
    for a, z, rname in regions:
        for m in STR.finditer(b, a, z):
            s = m.group().decode("ascii")
            t = rewrite(s)
            if t == s:
                continue
            if len(t) != len(s):
                raise fs.Refuse("internal: length changed for %r" % s)
            out[m.start():m.end()] = t.encode()
            edits.append({"file_offset": m.start(), "region": rname, "old": s, "new": t})
    # only edited bytes differ
    undo = bytearray(out)
    for e in edits:
        undo[e["file_offset"]:e["file_offset"] + len(e["old"])] = e["old"].encode()
    if bytes(undo) != b:
        raise fs.Refuse("internal: bytes changed outside the edits")
    new = bytes(out)
    # dead names must not collide with a name the binary already has
    names = set(KNOB.findall(b.decode("latin-1")))
    for e in edits:
        for k in KNOB.findall(e["new"]):
            if k.startswith("DXVK_PS4_Q") and k in names:
                raise fs.Refuse("dead name %s collides with an existing name" % k)
    if not is_self and drop_symtab:
        new = cut_symtab(new)
    if not is_self:   # a non-zero header checksum is kept valid (header field only)
        at = struct.unpack_from("<I", new, 0x3c)[0] + 24 + 64
        old_ck = struct.unpack_from("<I", new, at)[0]
        if old_ck:
            ck = pe_checksum(new)
            new = new[:at] + struct.pack("<I", ck) + new[at + 4:]
            edits.append({"file_offset": at, "region": "pe-header", "old": "CheckSum 0x%x" % old_ck,
                          "new": "CheckSum 0x%x" % ck})
    scope = new
    if not is_self and not drop_symtab:
        pe = struct.unpack_from("<I", new, 0x3c)[0]
        ptr = struct.unpack_from("<I", new, pe + 12)[0]
        scope = new[:ptr] if ptr else new
    left = [t for t in MUST_GO if t.encode() in scope]
    if left:
        raise fs.Refuse("still present after the rewrite (inside a string we do not own whole): %s" % left)
    return new, edits


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("inp")
    ap.add_argument("out")
    ap.add_argument("--receipt")
    ap.add_argument("--drop-symtab", action="store_true")
    ap.add_argument("--any", action="store_true")
    a = ap.parse_args(argv)
    with open(a.inp, "rb") as f:
        b = f.read()
    sha = hashlib.sha256(b).hexdigest()
    if sha[:8] not in PINS and not a.any:
        print("engine_prod: REFUSED: %s is not a pinned input (%s)" % (sha[:8], ", ".join(PINS)), file=sys.stderr)
        return 2
    try:
        new, edits = prod_bytes(b, drop_symtab=a.drop_symtab)
    except fs.Refuse as e:
        print("engine_prod: REFUSED:", e, file=sys.stderr)
        return 2
    with open(a.out, "wb") as f:
        f.write(new)
    nsha = hashlib.sha256(new).hexdigest()
    rec = {"schema": 1, "tool": "engine_prod", "input": os.path.basename(a.inp), "input_sha256": sha,
           "input_build": PINS.get(sha[:8], "unpinned"), "output": os.path.basename(a.out), "output_sha256": nsha,
           "drop_symtab": a.drop_symtab, "edits": edits}
    if a.receipt:
        with open(a.receipt, "w") as f:
            json.dump(rec, f, indent=1)
    print("%s -> %s %d edits" % (sha[:8], nsha[:8], len(edits)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
