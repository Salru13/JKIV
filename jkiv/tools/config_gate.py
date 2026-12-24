#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
# Copyright 2026 XxXJoker13XxX and contributors
"""Config gate: is what a player gets the setup that was measured?

The real launcher code presses PLAY for both games on a fresh folder (the pack's own ini files, a stand-in GTAIV.exe).
Every config file that is there afterwards is compared key by key:

  game folder ini / cfg     with the measured setup (<evidence>/live-ini)
  profile, user.reg, dxvk.conf, vklift, radvg.env, flags, fast wait, decommit keep
                            with engine.ini.in, read here by a second reader

A difference passes only when ALLOW names it with both values. Anything else, a missing file, and an ALLOW line that no
longer matches anything, fail the gate (exit 1).

  config_gate.py [--files <staged jkiv-files>] [--launcher <launcher dir>] [--evidence <evidence/vcange>] [-v]

Without --files the engine set is built with stand-in binaries (configs are the real ones). Runs on Linux / WSL.
"""
import argparse, hashlib, os, re, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
JKIV = os.path.dirname(HERE)
SET = "std-38"
ZP, IVT, FFC = "ZolikaPatch.ini", "IVTweaker.ini", "GTAIV.EFLC.FusionFix.cfg"

# (game, file, section.key, player gets, measured setup has, why it may differ). "-" = the key is not there.
_LOOK = "the pack's own picture and camera choice; the test folder is a copy of the pack since 2026-12-17"
_CAM = "camera feel, the player's choice; no cost"
ALLOW = [
    ("vc", ZP, "options.bikefeetfix", "0", "1", "both patch one instruction and the game can die at start; FusionFix makes the fix (V276)"),
    ("vc", ZP, "options.skipintro", "0", "1", "the player sees the pack's intro; no effect after it"),
    ("vc", IVT, "limitadjuster.maxgameheap", "600000", "400000", "OPEN: pack value, in the test folder since 2026-12-17; 400000 never compared on this stack"),
    ("vc", FFC, "main.graphicsapi", "0", "1", "0 = DirectX 9, the only path to JKIV's renderer; set at PLAY"),
    ("vc", FFC, "main.windowed", "1", "0", "no effect: the profile fixes the display"),
    ("vc", FFC, "framelimit.fpslimitpreset", "-", "2", "no such line in the pack: the limiter stays at its default, Off"),
    ("vc", FFC, "misc.antialiasing", "-", "7", "no such line in the pack: FusionFix's default"),
    ("vc", FFC, "misc.cameraturnspeedkbincar", "0", "3", _CAM),
    ("vc", FFC, "misc.delaybeforecenteringcamerakb", "0", "4", _CAM),
] + [("vc", FFC, k, v, "-", _LOOK) for k, v in (
    ("main.motionblur", "3"), ("main.bloom", "1"), ("misc.sunshafts", "1"), ("misc.unclamplighting", "1"), ("misc.tonemapping", "1"),
    ("misc.depthoffield", "5"), ("misc.screenfilter", "8"), ("misc.distantlights", "1"), ("misc.centeredvehcam", "1"),
    ("misc.centeredfootcam", "1"), ("misc.alwaysshowbullettraces", "1"), ("misc.turnindicators", "1"), ("misc.alwaysrun", "0"),
    ("misc.transparentmapmenu", "1"), ("misc.timedevents", "1"), ("fog.volumetricfog", "1"), ("shadows.extranightshadows", "3"))]

# measured ini files of plugins that PLAY sets aside (they do not run on PS4)
NOT_LOADED = {"gtaiv.xboxraindroplets.ini", "volumetriclights.ini", "zmenuiv.ini"}
# GTA IV: only the files JKIV lays on. The game does not load the VC pack's plugins.
IV_FILES = {"gtaiv.eflc.fusionfix.ini", "xlivelessaddon.ini"}


def ini(path):
    """{section.key: value}, lower-case keys, comments off; the last line of a key wins (with a list of doubles)."""
    out, sec, dup = {}, "", []
    for line in open(path, encoding="utf-8-sig", errors="replace"):
        line = line.strip()
        if not line or line[0] in ";#" or line.startswith("//"):
            continue
        if line[0] == "[" and "]" in line:
            sec = line[1:line.index("]")].strip().lower()
            continue
        if "=" not in line:
            continue
        k, v = line.split("=", 1)
        v = re.split(r"\s+//|\s*;", v, maxsplit=1)[0].strip().strip('"')
        k = (sec + "." if sec else "") + k.strip().lower()
        if k in out and out[k] != v:
            dup.append(k)
        out[k] = v
    return out, dup


def fake_exe(path, soi):
    """A PE32 with file version 1.0.8.0, the image size of the game and an import of xlive.dll."""
    d = bytearray(0x600)
    d[0:2] = b"MZ"
    struct.pack_into("<I", d, 0x3C, 0x80)
    d[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<H", d, 0x86, 1)              # one section
    struct.pack_into("<H", d, 0x94, 0xE0)           # size of the optional header
    o = 0x98
    struct.pack_into("<H", d, o, 0x10B)
    struct.pack_into("<I", d, o + 56, soi)
    struct.pack_into("<I", d, o + 92, 16)
    struct.pack_into("<I", d, o + 104, 0x1000)      # import table
    struct.pack_into("<IIII", d, o + 0xE0 + 8, 0x200, 0x1000, 0x200, 0x400)
    struct.pack_into("<IIIII", d, 0x400, 0, 0, 0, 0x1080, 0x1080)
    d[0x480:0x48A] = b"xlive.dll\0"
    d[0x200:0x204] = b"\xBD\x04\xEF\xFE"
    struct.pack_into("<II", d, 0x208, 1 << 16, 8 << 16)
    open(path, "wb").write(d)


def soi(src, name):
    m = re.search(r"%s\s+(0x[0-9a-fA-F]+)" % name, open(os.path.join(src, "jkiv_game.h")).read())
    return int(m.group(1), 16)


def put(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "w", newline="").write(text)


def make_files(files, staged, ev, tmp):
    """jkiv-files: engine set + FusionFix as staged, a three-line Wine seed."""
    os.makedirs(files)
    if staged:
        for d in ("engines", "fusionfix"):
            os.symlink(os.path.abspath(os.path.join(staged, d)), os.path.join(files, d))
    else:
        s = os.path.join(tmp, "stand-in")
        for n in ("d3d9.dll", "vcfast-vc.asi", "vcfast-iv.asi", "xlive.dll", "XLivelessAddon.asi"):
            put(os.path.join(s, n), "stand-in " + n)
        shutil.copy(os.path.join(ev, "pack-top", "XLivelessAddon.ini"), s)
        subprocess.run([sys.executable, "-I", os.path.join(JKIV, "engines", "make_engine_set.py"), os.path.join(JKIV, "engines", SET),
                        os.path.join(files, "engines", SET)] + ["%s=%s" % (n, os.path.join(s, n)) for n in sorted(os.listdir(s))],
                       check=True, stdout=subprocess.DEVNULL, env=dict(os.environ, JK_TEST_UNPINNED="1"))
        put(os.path.join(files, "engines", "engines.ini"), "[engines]\ndefault = %s\n" % SET)
        for g in ("gtaiv", "vc"):   # the shipped FusionFix ini is the measured one (its checksum is in the package list)
            rows = []
            for n, src in (("GTAIV.EFLC.FusionFix.asi", None), ("GTAIV.EFLC.FusionFix.ini", os.path.join(ev, "live-ini", "GTAIV.EFLC.FusionFix.ini"))):
                b = open(src, "rb").read() if src else b"stand-in FusionFix"
                p = os.path.join(files, "fusionfix", g, "plugins", n)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                open(p, "wb").write(b)
                rows.append("%s plugins/%s\n" % (hashlib.sha256(b).hexdigest(), n))
            put(os.path.join(files, "fusionfix", g, "files.txt"), "".join(rows))
    reg = 'WINE REGISTRY Version 2\n;; All keys relative to \\\\User\\\\S-1-5-21-0-0-0-1000\n\n[Environment] 1700000000\n"TEMP"="C:\\\\Temp"\n\n'
    h = hashlib.sha256(reg.encode()).hexdigest()
    put(os.path.join(files, "seed", "objects", h), reg)
    put(os.path.join(files, "seed", "index.txt"),
        "JKSEED 1\nd drive_c\nd drive_c/windows\nd drive_c/windows/syswow64\nf %s %d user.reg obj\n" % (h, len(reg)))


def engine_want(path, g, sysdir):
    """What engine.ini.in gives a player: 1.0.8.0, the one frame mode, every switch at its default (off)."""
    secs, cur = {}, None
    for line in open(path, encoding="utf-8"):
        line = line.strip()
        if not line or line[0] in ";#":
            continue
        if line[0] == "[":
            cur = secs.setdefault(line.strip("[]"), [])
        else:
            k, v = line.split("=", 1)
            cur.append((k.strip(), v.strip()))
    w = {"penv": {}, "env": {}, "senv": {}, "radv": {}}
    one = {}
    for s in ("common", "game." + g, "tier." + g, "fps60", "game.%s.fps60" % g, "tier.%s.fps60" % g, "hud.off", "logs.off"):
        for k, v in secs.get(s, []):
            v = v.replace("@CACHE@", "%s/cache/%s" % (sysdir, g)).replace("@SYS@", sysdir)
            if k in w:
                n, x = v.split("=", 1)
                w[k][n] = x
            elif k == "unset":
                for t in ("penv", "env", "senv"):
                    w[t].pop(v, None)
            else:
                one[k] = v
    sep = dict(secs["set"])["server_env_sep"]
    w["env"]["DXVK_PS4_SERVER_ENV"] = sep.join("%s=%s" % x for x in w["senv"].items())
    comp = {k: v.split()[0] for k, v in secs["component"]}
    return w, one, comp


def read(path):
    return open(path, encoding="utf-8", errors="replace").read() if os.path.isfile(path) else None


def pairs(text):
    return dict(l.split("=", 1) for l in (text or "").splitlines() if "=" in l)


def fixed(profile):
    """The profile's lines that are the same on every console (no env, no paths)."""
    rows = (l.split(" = ", 1) for l in profile.splitlines() if " = " in l)
    return {k: v for k, v in rows if k not in ("env", "id", "name", "executable", "working_directory", "prefix")}


def gate(a):
    ev = a.evidence
    src = os.path.join(a.launcher, "src")
    bad, used, nkeys = [], set(), 0

    def diff(g, name, got, want):
        nonlocal nkeys
        for k in sorted(set(got) | set(want)):
            nkeys += 1
            x, y = got.get(k, "-"), want.get(k, "-")
            if x == y:
                continue
            for i, r in enumerate(ALLOW):
                if r[:5] == (g, name, k, x, y):
                    used.add(i)
                    if a.v:
                        print("   allowed  %-5s %s %s: %s, measured %s (%s)" % (g, name, k, x, y, r[5]))
                    break
            else:
                bad.append("%-5s %s %s: the player gets %s, measured %s" % (g, name, k, x, y))

    with tempfile.TemporaryDirectory(prefix="jkiv-gate-") as tmp:
        files, root = os.path.join(tmp, "app", "jkiv-files"), os.path.join(tmp, "JKIV")
        os.makedirs(os.path.dirname(files))
        make_files(files, a.files, ev, tmp)
        exe = os.path.join(tmp, "play")
        srcs = [os.path.join(src, f) for f in sorted(os.listdir(src)) if f.endswith(".c")]
        subprocess.run(["bash", os.path.join(a.launcher, "tools", "bake_assets.sh"), os.path.join(tmp, "gen")], check=True, stdout=subprocess.DEVNULL)
        subprocess.run(["cc", "-std=c11", "-D_DEFAULT_SOURCE", "-O0", "-w", "-I" + src, "-I" + os.path.join(tmp, "gen"), "-o", exe,
                        os.path.join(HERE, "config_gate_play.c")] + srcs + [os.path.join(tmp, "gen", "jk_font_data.c"), "-lm"], check=True)
        # the player's folders: GTA IV without any plugin, Vice City with the pack's own ini files
        for d, name in (("GTAIV", "JKIV_SOI_IV"), ("VC", "JKIV_SOI_VC")):
            os.makedirs(os.path.join(root, d))
            fake_exe(os.path.join(root, d, "GTAIV.exe"), soi(src, name))
        plug = os.path.join(root, "VC", "plugins")
        shutil.copytree(os.path.join(ev, "pack-top", "plugins"), plug)
        for n in (ZP, IVT, "XLivelessAddon.ini"):
            shutil.copy(os.path.join(ev, "pack-top", n), plug)
        os.makedirs(os.path.join(root, "VC", "update"))
        r = subprocess.run([exe, files, root], stderr=subprocess.PIPE, text=True)
        if r.returncode != 0:
            print(r.stderr)
            print("config gate: PLAY did not get through")
            return 1
        if a.v:
            print(r.stderr, end="")
        # 1. the ini and cfg files in the game folders
        live = {n.lower(): n for n in os.listdir(os.path.join(ev, "live-ini")) if n.lower().endswith((".ini", ".cfg"))}
        for g, d in (("gtaiv", "GTAIV"), ("vc", "VC")):
            have = {}
            for dp, _, fs in os.walk(os.path.join(root, d)):
                for f in fs:
                    if f.lower().endswith((".ini", ".cfg")):
                        if f.lower() in have:
                            bad.append("%-5s %s is there twice" % (g, f))
                        have[f.lower()] = os.path.join(dp, f)
            must = IV_FILES if g == "gtaiv" else set(live) - NOT_LOADED
            for n in sorted(must - set(have)):
                bad.append("%-5s %s: the player does not get this file" % (g, n))
            for n in sorted(set(have) - must):
                bad.append("%-5s %s: not in the measured setup" % (g, n))
            for n in sorted(must & set(have)):
                got, dup = ini(have[n])
                want, _ = ini(os.path.join(ev, "live-ini", live[n]))
                bad += ["%-5s %s %s: set twice with different values" % (g, live[n], k) for k in dup]
                diff(g, live[n], got, want)
        # 2. the engine files in System/ (written for the game that starts: VC was last, GTA IV gets its own run)
        for g in ("vc", "gtaiv"):
            sysdir = os.path.join(root, "System")
            if g == "gtaiv":
                shutil.move(os.path.join(root, "VC"), os.path.join(tmp, "VC-away"))
                subprocess.run([exe, files, root], stderr=subprocess.DEVNULL)   # stops at the missing VC: GTA IV's files are the last written
            w, one, comp = engine_want(os.path.join(JKIV, "engines", SET, "engine.ini.in"), g, sysdir)
            prof = read(os.path.join(sysdir, "profiles", "jkiv-%s.profile" % g)) or ""
            diff(g, "profile env", pairs("\n".join(l[6:] for l in prof.splitlines() if l.startswith("env = "))), w["penv"])
            base = read(os.path.join(JKIV, "engines", SET, "profile.%s.base" % g))
            diff(g, "profile", fixed(prof), fixed(base.replace("@WINEDEBUG@", one["winedebug"])))
            reg = read(os.path.join(sysdir, "prefixes", g, "user.reg")) or ""
            env = {m.group(1): m.group(2).replace("\\\\", "\\") for m in re.finditer(r'^"((?:DXVK_|VCFAST_|JKIV_)\w*)"="(.*)"$', reg, re.M)}
            diff(g, "user.reg", env, w["env"])
            diff(g, "radvg.env", pairs(read(os.path.join(sysdir, "radvg.env"))), w["radv"])
            conf = read(os.path.join(sysdir, "engine", "dxvk.conf"))
            keep = one.get("decommit_keep", "0")
            diff(g, "switches", {
                "dxvk.conf": conf or "-", "vklift": (read(os.path.join(sysdir, "vklift_g.txt")) or "-").strip(),
                "flags": (read(os.path.join(sysdir, "engine", "flags.txt")) or "-").strip(),
                "fastwait": "1" if os.path.exists(os.path.join(sysdir, "prefixes", g, "pw_fastwait")) else "0",
                "decommit_keep": (read(os.path.join(sysdir, "prefixes", g, "pw_decommit_keep")) or "0").strip()},
                {"dxvk.conf": read(os.path.join(JKIV, "engines", SET, comp[one["conf"]])), "vklift": one["vklift"], "flags": one.get("flags", "-"),
                 "fastwait": one.get("fastwait", "0"), "decommit_keep": keep})
    for i, r in enumerate(ALLOW):
        if i not in used:
            bad.append("%-5s %s %s: the allowed difference is not there any more, take its line out" % r[:3])
    for b in bad:
        print("   DIFFERENT " + b)
    print("config gate: %s (%d keys, %d allowed differences, %d not allowed)" % ("FAIL" if bad else "OK", nkeys, len(used), len(bad)))
    for r in ALLOW:
        if r[5].startswith("OPEN"):
            print("   still open: %s %s %s" % (r[0], r[2], r[5][6:]))
    return 1 if bad else 0


def find_evidence():
    d = os.environ.get("JK_MAIN_REPO") or JKIV
    while True:
        p = os.path.join(d, "evidence", "vcange")
        if os.path.isdir(os.path.join(p, "live-ini")) and os.path.isdir(os.path.join(p, "pack-top")):
            return p
        if os.path.dirname(d) == d:
            return None
        d = os.path.dirname(d)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--files")
    ap.add_argument("--launcher", default=os.path.join(JKIV, "launcher"))
    ap.add_argument("--evidence", default=find_evidence())
    ap.add_argument("-v", action="store_true")
    args = ap.parse_args()
    if not args.evidence:
        sys.exit("config gate: no measured setup (evidence/vcange/live-ini and pack-top): set JK_MAIN_REPO")
    sys.exit(gate(args))
