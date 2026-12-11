#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Equal-length rename of other-project and build-host words in everything the PKG ships (owner: a clean prod PKG).

  neutral_words.py list LIST OUTDIR FSELF   LIST = make_pkg's files.tsv (<path in pkg>\\t<source>): every listed file
                                            holding a word is written renamed to OUTDIR/<new path> and LIST points
                                            there; a word in the path in the package is renamed too
  neutral_words.py tree DIR FSELF           DIR = a hardlinked copy of a Wine prefix: files are replaced by renamed
                                            new files (os.replace keeps the link's original), names are renamed, and
                                            registry keys of other games are dropped
  neutral_words.py check LIST               the hard stop: exit 1 if any listed file (content or path) still holds
                                            a word outside the exact exempt tokens below

The words and their equal-length neutral names (the letter case of each hit is kept letter by letter, so
"Blur.exe" -> "Jkiv.exe" and "wowprospero" -> "wowjkivhost" in every file at once: a name one file uses and
another looks up stays the same on both sides):
"""
import base64
import hashlib
import importlib.util
import os
import re
import sys

WORDS = [("prospero", "jkivhost"), ("jk4speed", "jkivbase"), ("jkflow", "jkivrt"), ("jk4new", "jkivnw"), ("nfsmw", "jkivg"),
         ("blur", "jkiv"), ("codex_scratch", "jkiv_buildsrc"), ("/home/", "/work/"), ("\\home\\", "\\work\\")]
__doc__ += "".join(f"  {o!r:18s} -> {n!r}\n" for o, n in WORDS)
__doc__ += """
Exempt (never renamed, allowed by the check): the two unmodified third-party FusionFix files (GPL, byte-identical),
and a hit whose whole token is a generic third-party name in EXEMPT_TOKENS (DOM events, Vulkan/SPIR-V extension
names, Direct2D effect names, shader variables): renaming those would change what the code means.
"""
# list mode renames the runtime only (Wine, the PRX modules, the title); our staged files (launcher data, engine set
# with its pinned shas, licences) are only checked: a word there is a build error to fix at its source
RENAME_ROWS = re.compile(r"^(win/|sce_module/|eboot\.bin$)")
EXEMPT_PATHS = re.compile(r"^jkiv-files/fusionfix/(gtaiv|vc)/plugins/GTAIV\.EFLC\.FusionFix\.(asi|ini)$")
EXEMPT_TOKENS = {
    # Wine mshtml: the DOM blur event
    "onblur", "blur", "DISPID_EVMETH_ONBLUR", "DISPID_HTMLELEMENTEVENTS_ONBLUR", "DISPID_HTMLWINDOWEVENTS_ONBLUR",
    "DISPID_HTMLELEMENTEVENTS2_ONBLUR", "DISPID_HTMLWINDOWEVENTS2_ONBLUR", "DISPID_HTMLDOCUMENTEVENTS2_ONBLUR",
    "DISPID_HTMLDOCUMENTEVENTS_ONBLUR", "DISPID_IHTMLELEMENT2_BLUR", "DISPID_IHTMLWINDOW2_BLUR",
    # Wine d2d1: the built-in effect names and properties
    "Blur", "BlurStandardDeviation", "GaussianBlur", "DirectionalBlur",
    # Vulkan / SPIR-V names in the Mesa driver
    "rayTracingMotionBlur", "rayTracingMotionBlurPipelineTraceRaysIndirect", "VkPhysicalDeviceRayTracingMotionBlurFeaturesNV",
    "VK_NV_ray_tracing_motion_blur", "VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_MOTION_BLUR_FEATURES_NV",
    "SpvCapabilityRayTracingMotionBlurNV", "VK_NV_RAY_TRACING_MOTION_BLUR_EXTENSION_NAME",
    "VK_NV_RAY_TRACING_MOTION_BLUR_SPEC_VERSION", "MotionBlur", "motion_blur", "MOTION_BLUR",
    # shader source in Wine's d3dx / d2d1
    "blurThreshold", "blurredValue",
}
# a bare "blur"/"Blur" token is exempt only inside these third-party phrases (d2d1 effect names, mshtml)
EXEMPT_BARE = [b"Gaussian Blur", b"Directional Blur", b"onblur"]
SELF_MAGIC = b"\x4f\x15\x3d\x1d"
TOKEN = re.compile(rb"[A-Za-z0-9_]")
DROP_REG_KEYS = re.compile(r"^\[(Software\\\\(Wow6432Node\\\\)?EA Games\\\\)", re.I)


def cased(old, new, hit):
    out = []
    for o, n, h in zip(old, new, hit):
        out.append(n.upper() if h.isupper() else n.lower() if h.isalpha() else n)
    return "".join(out)


def patterns():
    for old, new in WORDS:
        yield old, new, re.compile(re.escape(old.encode()), re.I), 1
        yield old, new, re.compile(re.escape(old.encode("utf-16-le")), re.I), 2


def token_at(data, start, end, width):
    a, b = start, end
    while a - width >= 0 and TOKEN.match(data[a - width:a - width + 1]) and (width == 1 or data[a - 1] == 0):
        a -= width
    while b + width <= len(data) and TOKEN.match(data[b:b + 1]) and (width == 1 or data[b + 1] == 0):
        b += width
    t = data[a:b]
    return (t[::2] if width == 2 else t).decode("latin1"), a, b


# Wine itself (win/, the seed prefix) uses "blur" in Windows/DOM/D2D API names (DwmEnableBlurBehindWindow,
# NtDCompositionSetBlurredWallpaperSurface, HTMLElement2_blur, onblur, ChromaBlurRadius ...): there only our own
# switches are renamed (the same names the title sets). Our builds (sce_module/, the title) rename every blur token
# except EXEMPT_TOKENS.
OWN_BLUR = re.compile(r"PW_BLUR_|BLUR_DSOUND|pw_blur_|Blur\.exe|blur-n", re.I)
THIRD = [False]


def exempt(data, start, end, width):
    tok, a, b = token_at(data, start, end, width)
    if THIRD[0] and "blur" in tok.lower():
        x, y = a, b   # the token with its dots and dashes (Blur.exe, blur-native248)
        while x - width >= 0 and data[x - width:x - width + 1] in b".-" or (x - width >= 0 and TOKEN.match(data[x - width:x - width + 1])):
            x -= width
        while y + width <= len(data) and (data[y:y + 1] in b".-" or TOKEN.match(data[y:y + 1])):
            y += width
        ctx = (data[x:y][::2] if width == 2 else data[x:y]).decode("latin1")
        if not OWN_BLUR.search(tok) and not OWN_BLUR.search(ctx):
            return True
    if tok in EXEMPT_TOKENS and tok.lower() != "blur":
        return True
    if tok.lower() == "blur" or tok == "onblur":
        for ph in EXEMPT_BARE:
            p = ph if width == 1 else ph.decode().encode("utf-16-le")
            i = data.rfind(p, max(0, a - len(p)), b + len(p))
            if i >= 0 and i <= a and i + len(p) >= b:
                return True
    return False


def hits(data):
    """[(start, end, width, old, new)] of every non-exempt word hit."""
    out = []
    for old, new, rx, width in patterns():
        for m in rx.finditer(data):
            if not exempt(data, m.start(), m.end(), width):
                out.append((m.start(), m.end(), width, old, new))
    return out


RENAMED = {}   # token -> count: what list/tree renamed, written as renamed-tokens.txt for review


def rename_bytes(data, hs):
    for s, e, w, *_ in hs:
        tok = token_at(data, s, e, w)[0]
        RENAMED[tok] = RENAMED.get(tok, 0) + 1
    b = bytearray(data)
    for s, e, w, old, new in hs:
        hit = (data[s:e][::2] if w == 2 else data[s:e]).decode("latin1")
        rep = cased(old, new, hit).encode("utf-16-le" if w == 2 else "latin1")
        assert len(rep) == e - s
        b[s:e] = rep
    return bytes(b)


def load_fself(path):
    spec = importlib.util.spec_from_file_location("fself_strswap", path)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


NID_SUFFIX = bytes.fromhex("518D64A635DED8C1E6B039B1C3E55230")


def nid(name):
    """The SCE symbol id of a name: sha1(name + suffix)[:8] as a little-endian u64, big-endian base64, '/' -> '-'."""
    v = int.from_bytes(hashlib.sha1(name.encode() + NID_SUFFIX).digest()[:8], "little")
    return base64.b64encode(v.to_bytes(8, "big")).decode().rstrip("=").replace("/", "-")[:11]


def nid_pairs(datas):
    """(old NID, new NID) for every renamed symbol-like token in these files: a PRX that exports or imports a
    renamed name by id (ntdll's __wine_..._native_wow64_caps) must carry the new name's id, or dlsym fails."""
    out = {}
    for data in datas:
        for s, e, w, old, new in hits(data):
            if w != 1:
                continue
            tok, a, b = token_at(data, s, e, w)
            if len(tok) < 8 or not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", tok):
                continue
            ntok = rename_bytes(data[a:b], [(s - a, e - a, 1, old, new)]).decode("latin1")
            ntok = rename_path(ntok)
            out[nid(tok).encode()] = nid(ntok).encode()
    return out


NIDS = {}


def renamed_file(data, fself):
    hs = hits(data)
    if not hs:
        return None, 0
    if data[:4] == SELF_MAGIC:
        # the fself_strswap rules: a fake SELF only, every hit wholly inside one file-backed segment
        ents = fself.entries(data)
        fself.check_fake(data, ents)
        segs = [(e["offset"], e["offset"] + e["filesz"]) for e in ents if e["blocks"]]
        for s, e, *_ in hs:
            if not any(a <= s and e <= b for a, b in segs):
                raise SystemExit(f"neutral_words: SELF hit at {s:#x} is outside the file-backed segments")
    out = rename_bytes(data, hs)
    if data[:4] == SELF_MAGIC:
        for o, n in NIDS.items():
            i = out.find(o + b"#")
            while i >= 0:
                if not any(a <= i and i + len(o) <= b for a, b in segs):
                    raise SystemExit(f"neutral_words: NID {o.decode()} at {i:#x} is outside the file-backed segments")
                out = out[:i] + n + out[i + len(n):]
                print(f"   nid {o.decode()} -> {n.decode()} at {i:#x}")
                i = out.find(o + b"#", i + 1)
    if len(out) != len(data) or hits(out):
        raise SystemExit("neutral_words: rename left a word or changed the size")
    return out, len(hs)


def rename_path(rel):
    out = rel
    for old, new in WORDS:
        out = re.sub(re.escape(old), lambda m: cased(old, new, m.group()), out, flags=re.I)
    return out


def drop_reg_keys(text):
    """Drop whole registry keys of other games (the seed prefix was made by an earlier launcher)."""
    out, skip, dropped = [], False, 0
    for line in text.split("\n"):
        if line.startswith("["):
            skip = bool(DROP_REG_KEYS.match(line))
            dropped += skip
        if not skip:
            out.append(line)
    return "\n".join(out), dropped


def write_new(path, data):
    tmp = path + ".nw-tmp"
    with open(tmp, "wb") as f:
        f.write(data)
    os.replace(tmp, path)


def third(rel):
    return rel.startswith("win/") or rel.startswith("jkiv-files/seed/")


def do_list(lst, outdir, fself):
    rows = [l.rstrip("\n").split("\t") for l in open(lst, encoding="utf-8") if l.strip()]
    new_rows, changed, total = [], 0, 0
    for rel, src in rows:
        if RENAME_ROWS.match(rel) and open(src, "rb").read(4) == SELF_MAGIC:
            THIRD[0] = third(rel)
            NIDS.update(nid_pairs([open(src, "rb").read()]))
    for rel, src in rows:
        if EXEMPT_PATHS.match(rel) or not RENAME_ROWS.match(rel):
            new_rows.append((rel, src)); continue
        nrel = rename_path(rel)
        THIRD[0] = third(rel)
        data = open(src, "rb").read()
        out, n = renamed_file(data, fself)
        if out is not None:
            dst = os.path.join(outdir, nrel)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            write_new(dst, out)
            print(f"   rename {n:5d} {hashlib.sha256(data).hexdigest()[:8]} -> {hashlib.sha256(out).hexdigest()[:8]} {nrel}")
            src, changed, total = dst, changed + 1, total + n
        elif nrel != rel:
            print(f"   rename  path {rel} -> {nrel}")
        new_rows.append((nrel, src))
    with open(lst + ".nw-tmp", "w", encoding="utf-8") as f:
        f.writelines(f"{r}\t{s}\n" for r, s in new_rows)
    os.replace(lst + ".nw-tmp", lst)
    print(f"   renamed words: {total} hits in {changed} files")
    with open(os.path.join(outdir, "renamed-tokens.txt"), "w", encoding="utf-8") as f:
        f.writelines(f"{n:6d} {t}\n" for t, n in sorted(RENAMED.items(), key=lambda x: x[0].lower()))


def do_tree(top, fself):
    THIRD[0] = True
    total = files = dropped = 0
    for dp, dns, fns in os.walk(top):
        for fn in fns:
            p = os.path.join(dp, fn)
            if os.path.islink(p):
                continue
            data = open(p, "rb").read()
            if fn.endswith(".reg"):
                text, d = drop_reg_keys(data.decode("utf-8", "surrogateescape"))
                if d:
                    data = text.encode("utf-8", "surrogateescape"); dropped += d
                    write_new(p, data)
            out, n = renamed_file(data, fself)
            if out is not None:
                write_new(p, out); total += n; files += 1
    # names, deepest first
    for dp, dns, fns in os.walk(top, topdown=False):
        for n in fns + dns:
            nn = rename_path(n)
            if nn != n:
                os.rename(os.path.join(dp, n), os.path.join(dp, nn))
                print(f"   rename  name {os.path.relpath(os.path.join(dp, n), top)} -> {nn}")
    with open(os.path.join(os.path.dirname(top.rstrip("/")), "seed-renamed-tokens.txt"), "w", encoding="utf-8") as f:
        f.writelines(f"{n:6d} {t}\n" for t, n in sorted(RENAMED.items(), key=lambda x: x[0].lower()))
    print(f"   seed: {total} word hits in {files} files renamed, {dropped} foreign registry keys dropped")


def do_check(lst):
    bad = 0
    for line in open(lst, encoding="utf-8"):
        rel, src = line.rstrip("\n").split("\t")[:2]
        if EXEMPT_PATHS.match(rel):
            continue
        if rename_path(rel) != rel:
            print(f"   WORD in name: {rel}"); bad += 1
        THIRD[0] = third(rel)
        hs = hits(open(src, "rb").read())
        if hs:
            s, e, w, old, _ = hs[0]
            print(f"   WORD {old!r} x{len(hs)}: {rel}"); bad += 1
    print(f"   word check: {bad} files")
    return 1 if bad else 0


def main(argv):
    if len(argv) == 5 and argv[1] == "list":
        do_list(argv[2], argv[3], load_fself(argv[4]))
    elif len(argv) == 4 and argv[1] == "tree":
        do_tree(argv[2], load_fself(argv[3]))
    elif len(argv) == 3 and argv[1] == "check":
        return do_check(argv[2])
    else:
        sys.stderr.write(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
