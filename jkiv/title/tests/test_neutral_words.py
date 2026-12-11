#!/usr/bin/env python3
"""Host test of neutral_words.py: equal-length, case-kept renames; generic third-party tokens kept; reg keys dropped."""
import importlib.util, os, sys, tempfile
here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("nw", os.path.join(here, "..", "neutral_words.py"))
nw = importlib.util.module_from_spec(spec); spec.loader.exec_module(nw)
bad = 0
def check(c, what):
    global bad
    if not c: print("FAIL", what); bad += 1
src = (b"\0wowprospero.dll\0USER\0prospero\0This Blur.exe is\0pw_blur_name_from_orbis\0"
       b"/home/jkivbdx/codex_scratch/abi4/x.c\0Z:\\\\home\\\\jkivbd\\\\f.ttf\0jk4speed-dev.ini\0Jk4Speed\\\\NFSMW\0"
       b"onblur\0Gaussian Blur\0VK_NV_ray_tracing_motion_blur\0rayTracingMotionBlur\0blurThreshold\0"
       + "wowprospero".encode("utf-16-le") + b"\0\0")
out, n = nw.renamed_file(src, None)
check(len(out) == len(src), "size kept")
for want in (b"wowjkivhost.dll", b"\0jkivhost\0", b"This Jkiv.exe", b"pw_jkiv_name_from_orbis", b"/work/jkivbdx/jkiv_buildsrc/",
             b"Z:\\\\work\\\\jkivbd", b"jkivbase-dev.ini", b"JkiVbase\\\\JKIVG", b"onblur\0", b"Gaussian Blur\0",
             b"VK_NV_ray_tracing_motion_blur\0", b"rayTracingMotionBlur\0", b"blurThreshold\0", "wowjkivhost".encode("utf-16-le")):
    check(want in out, f"has {want!r}")
check(not nw.hits(out), "no word left")
check(nw.rename_path("win/wine/lib/wine/x86_64-windows/wowprospero.dll").endswith("wowjkivhost.dll"), "path renamed")
reg = ("[Software\\\\EA Games\\\\Need for Speed Most Wanted] 1\n\"Install Dir\"=\"Z:\\\\data\\\\Jk4Speed\\\\NFSMW\"\n\n"
       "[Software\\\\Wine] 1\n\"a\"=\"b\"\n")
t, d = nw.drop_reg_keys(reg)
check(d == 1 and "EA Games" not in t and "[Software\\\\Wine]" in t, "foreign reg key dropped")
with tempfile.TemporaryDirectory() as td:
    os.makedirs(f"{td}/drive_c/users/prospero/Documents")
    open(f"{td}/user.reg", "w").write('"USERPROFILE"="C:\\\\users\\\\prospero"\n')
    nw.do_tree(td, None)
    check(os.path.isdir(f"{td}/drive_c/users/jkivhost/Documents"), "user dir renamed")
    check("users\\\\jkivhost" in open(f"{td}/user.reg").read(), "reg user renamed")
check(nw.nid("__wine_prospero_native_wow64_caps") == "lfDI1qBO1go", "NID formula (ntdll's export)")
pairs = nw.nid_pairs([b"\0__wine_prospero_native_wow64_caps\0"])
check(pairs.get(b"lfDI1qBO1go") == nw.nid("__wine_jkivhost_native_wow64_caps").encode(), "renamed export gets its new NID")
nw.THIRD[0] = True
w = b"\0DwmEnableBlurBehindWindow\0HTMLElement2_blur\0PW_BLUR_DISPLAY_NAME\0NtDCompositionSetBlurredWallpaperSurface\0"
o, _ = nw.renamed_file(w, None)
check(b"DwmEnableBlurBehindWindow" in o and b"HTMLElement2_blur" in o and b"PW_JKIV_DISPLAY_NAME" in o
      and b"NtDCompositionSetBlurredWallpaperSurface" in o, "Wine API blur names kept, our switch renamed")
nw.THIRD[0] = False
print(f"test_neutral_words: {bad} failed")
sys.exit(1 if bad else 0)
