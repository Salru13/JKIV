# JKIV title and package

The JKIV title is the bench's relocatable Wine PS4 app (tree `native298-package277`) with the JKIV launcher linked in. Built offline in WSL; nothing here talks to a console. Official release: https://github.com/Salru13/JKIV.

Everything lives under `/data/JKIV`: the Wine library root is `/data/JKIV/System` (profiles, `prefixes/<game>`, engine, caches), the session logs go to `/data/JKIV/Logs`, the games are `/data/JKIV/GTAIV` and `/data/JKIV/VC`. PLAY composes `System/profiles/jkiv-<game>.profile` and restarts the title into it; when the game ends Wine exits and the title opens the launcher again. The title writes nothing under `/data/prospero-win`.

| File | What |
|---|---|
| `title-jkiv.patch` | Hunks on `prospero/native/wine64_main.c` (base sha256 `d4f56484…43ed`, checked by the build), `pw_diagnostics.c`, `ps5log.h` and `pw_wow_log_ps4.c`: the `/data/JKIV` roots, the launcher instead of the bench start page, the loader until the first frame, the session logs in `/data/JKIV/Logs`. |
| `jk_title_host.inc` | The launcher's `JkivServices` (video out, pad, clock, wall time, free space, USB, log and screen lines to ps5log, the folders). `build_id` is the internal `JKIV 1.00 r<N>` (logs and support bundle only; the screens show `JKIV 1.00`). |
| `build_title.sh` | Runs the launcher tests, bakes the font, prepares `$JK_TITLE_OUT` (default `~/orbis-win-host-bootstrap/jkiv-title-r1`), adds `launcher/src`, TweetNaCl (to `src/tweetnacl/`: `prospero/third_party` is a link into another tree and is never written), the font and the `.inc`, applies the patch, builds with `TITLE_ID=JKIV00001`. `JK_BUILD=r22` names the build (`jk_build.h`). |
| `make_pkg.sh` | Two steps (below): stages and checks the package, writes `jkiv-files/release.txt`, and after the owner's signature packs and validates the PKG with the SDK's `PkgTool.Core`. |
| `release_check.c` | The launcher's own release check (`jk_release_verify`) as a host tool; `make_pkg.sh` runs it on a mirror of the package. |
| `neutral_words.py`, `scrub_paths.py`, `prodcheck-allow.txt` | The shipped-bytes checks: no other-project or build-host word, no home path, no personal word. |
| `../tools/config_gate.py` | Step A runs it: the launcher's own code presses PLAY on fresh game folders, and every ini, profile and environment value a player then has is compared with the measured setup (`evidence/vcange/live-ini`, `engine.ini.in`). A difference passes only when the short `ALLOW` list in the script names it with both values and the reason. |
| `make_gp4.py`, `make_title_patch.*`, `check_prx_tail.py` | The GP4 writer, the patch tooling, the prx tail check. |
| `licenses/` | Licence texts shipped in `licenses/`. |

## Package contents

`eboot.bin` and `sce_module/relocated_wine_app.prx` from this build; the runtime slot jkiv-wine-3 (its modules in `sce_module/` and `win/wine/lib/wine/x86_64-unix/`, pinned: `runtime.lst` `8fb6b603`, ntdll `015d7de9`, wineserver `44798018`); `sce_module/libvulkan.prx` (vulkan slot, prod `df49c368`); `sce_module/dxvknative.prx` (the clean prod server `040b55db`); every other runtime file from the bench package 282 payload; `sce_sys/` (JKIV art, `param.sfo`); `jkiv-files/` (the engine set `engines/std-38/` with the client `0271c3ce` and vcfast `f2f7da82` / `63e1d502`, `engine.ini`; FusionFix for each game; the DXVK caches; `seed/`; `about/CREDITS.txt`; `release.txt` and, for the official release, `release.sig`); `licenses/`; `docs/README.md` (the player page). No game file, no mod file.

## Build (WSL)

```bash
JK_BUILD=r22 bash jkiv/title/build_title.sh
JK_BUILD=r22 JK_STEP=A JK_DENY_WORDS="..." bash jkiv/title/make_pkg.sh   # stage + checks + release.txt, then stop
# the owner signs $JK_TITLE_OUT/pkg-stage/jkiv-files/release.txt (raw 64-byte Ed25519) -> $JK_TITLE_OUT/release.sig
JK_BUILD=r22 JK_STEP=B bash jkiv/title/make_pkg.sh                      # verify + pack
```

Step A pins every input (runtime, server, client, vcfast, vulkan, the title's build id; any other file stops it before the old package is deleted), stages, runs the word, home-path and personal-word checks, then writes `release.txt`: `JKIV-RELEASE 1`, `build JKIV 1.00 r13`, and the SHA-256 of `eboot.bin`, `relocated_wine_app.prx`, `dxvknative.prx`, `ntdll.prx` and `wineserver.prx` at every installed path, `libvulkan.prx`, and every file under `jkiv-files/`, as shipped. It rehearses the check with the RFC 8032 test key (the launcher's own verifier on a mirror of the package, and the openssl verify step B uses), records the list's and the record's hashes, and prints the path and sha256 of `release.txt`.

Step B stops when `release.txt` or the file list changed since step A, when `release.sig` is missing (`JK_UNSIGNED=1` packs an Unofficial build), not 64 bytes, or does not verify against the public key in `launcher/src/jk_release_key.h` (openssl), or when the launcher's own check would not say OFFICIAL on the mirror. Then it packs and validates. No script here holds or uses the private key; the owner signs.

Inputs outside the repository (read only): the base tree `native298-package277`, the 282 payload, the SDK's `PkgTool.Core` (OpenSSL 1.1: `~/.cache/orbis-ports/openssl11/lib`), the pinned runtime, server, client, vcfast and vulkan files from the main checkout's `evidence/`, the clean seed prefix.
