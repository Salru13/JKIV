# JKIV launcher: integration guide

For whoever owns the title, Wine, DXVK and the package. The launcher is UI and file logic; the title (`jkiv/title/`) gives it the services below and acts on its decision. Design: `docs/launcher/JKIV-design.md`.

## The seam

```c
#include "jkiv_app.h"

JkivServices s = { ... };          /* filled by jk_title_launcher() in jkiv/title/jk_title_host.inc */
JkivDecision d;
int rc = jkiv_run(&s, &d);         /* runs until PLAY or close; < 0: no display */
if (rc == 0 && d.start) {
    /* restart the title into System/profiles/<d.profile_id>.profile with d.exe (Z:\data\JKIV\GTAIV\GTAIV.exe) */
}
jkiv_release();                    /* or keep the loader art until the game's first frame (jk_loader_release) */
```

### `JkivServices` (`src/jkiv_app.h`)

| Field | Required | What the title gives |
|---|---|---|
| `ctx` | | passed back to every callback |
| `present(ctx, frame)` | yes | copy the 1920x1080 BGRX frame to video out; `< 0` = display lost |
| `pad(ctx, &held, &pressed)` | | pad bits; `pressed` = new edges; `< 0` = no controller yet |
| `now_ns`, `sleep_us` | yes | monotonic clock; sleep |
| `wall_time(ctx, out, cap)` | | `YYYY-MM-DD_HHMM`; names bundle and backup folders |
| `screen(ctx, name)`, `log(ctx, line)` | | screen name and one line per event for the session log |
| `free_bytes(ctx, path)` | | free bytes on the volume of `path`; `< 0` unknown |
| `product_root` | yes | `/data/JKIV` |
| `system_root` | yes | `/data/JKIV/System` (the Wine library root) |
| `logs_dir` | yes | `/data/JKIV/Logs` |
| `files_dir` | yes | the package's `jkiv-files/` (`/app0/jkiv-files`, or the runtime root the title found it under) |
| `app_roots`, `napp_roots` | | where seed `app:` entries resolve (`/app0` and the title's other runtime roots) |
| `usb_dir` | | the root of a mounted USB drive, or NULL |
| `build_id` | | the internal build id, e.g. `JKIV 1.00 r13`: logs and the support bundle only, never drawn |
| `release_pk` | | NULL: the release key in `src/jk_release_key.h` (tests pass the RFC 8032 test key) |
| `local_user` | | the PS4 user name; masked in the support bundle |
| `console_model` | | `PS4`, `PS4 Pro` or NULL |
| `start_failure`, `failed_game` | | set when the previous PLAY died before the game's first frame (`jk_session`) |

### `JkivDecision`

| Field | Meaning |
|---|---|
| `start` | 1: start the game; 0: leave to the console's home |
| `game`, `fps60` | `JKIV_GTAIV` / `JKIV_VC`; the frame-rate choice (for the log; the profile is already on disk) |
| `profile_id` | `jkiv-gtaiv` / `jkiv-vc` |
| `exe` | the game's exe as a Wine path |

## Release badge and About (r13)

The package carries `jkiv-files/release.txt` (`JKIV-RELEASE 1`, `build JKIV 1.00 r13`, then `<sha256>  <path>` for `eboot.bin`, `sce_module/relocated_wine_app.prx`, `dxvknative.prx`, `ntdll.prx` and `wineserver.prx` (every installed path), `libvulkan.prx` and every file under `jkiv-files/`) and, for the official release, `jkiv-files/release.sig`: the raw 64-byte Ed25519 signature of `release.txt` by the owner's release key. The owner signs; `make_pkg.sh` only verifies with the public key.

`jkiv_app_init` checks it once per launcher start (`jk_release_verify`):

| State | Badge (top right, every screen) | About (right column) |
|---|---|---|
| OFFICIAL: the signature verifies and every listed file is at its hash | "Official Build by XxXJoker13XxX", green dot | OFFICIAL RELEASE, signed by the JKIV release key (ID), the official link `github.com/Salru13/JKIV` |
| CHANGED FILES: the signature verifies, some files differ or are missing | "Unofficial build" | CHANGED FILES, how many files differ, the link |
| UNOFFICIAL: no signature, or it does not verify, or the list cannot be read | "Unofficial build" | UNOFFICIAL BUILD and why (no signature / the signature does not match / the list could not be read), the link |

No state changes what the launcher or the game does: PLAY, RE-PATCH and every setting work the same in all three (test `release_badge`). Seed objects (`jkiv-files/seed/objects/<sha256>`) are named by their own hash and checked by `jk_seed` on every copy, so the badge check only requires them to be there; every other listed file is hashed at each start. The support bundle's `MANIFEST.txt` has `release: official|changed|unofficial`; the launcher log has the state, the file count and the build line.

Bottom right of every screen and the About heading show only `JKIV 1.00` (owner, r13); the build id with the engine set and seed checksums is in the support bundle's build line.

## What the launcher writes

Everything under `/data/JKIV`; nothing under `/data/prospero-win`.

| Path | When | What |
|---|---|---|
| `/data/JKIV/{GTAIV,VC,Logs,Import/GTAIV,Import/VC}`, `System/{engine,prefixes,profiles,games/<g>,backup,state,cache/<g>,runtime}` | every open | the folders (`jkiv_layout_make`); never inside a game folder |
| `System/prefixes/<g>` | first PLAY of a game, FRESH WINE SETUP | the Wine prefix from the seed (`jk_seed`, marker `.jkseed-complete`); an older seed's prefix is renamed aside, never deleted |
| `System/prefixes/<g>/drive_c/windows/syswow64/d3d9.dll` | PLAY | the engine set's client |
| `System/prefixes/<g>/pw_fastwait`, `pw_decommit_keep` | PLAY | written or removed from the engine set's `fastwait` / `decommit_keep` |
| `System/profiles/jkiv-<g>.profile`, `System/engine/{dxvk.conf,flags.txt}` | PLAY | composed from the engine set (`jkiv_engine`) and the player's settings |
| `<game>/vcfast.asi` | PLAY, GTA IV 1.0.8.0 and VC | our vcfast; a file there that is not ours is backed up first to `System/backup/<g>/<stamp>/` |
| `<game>/plugins/GTAIV.EFLC.FusionFix.*` (+ files in `fusionfix/<g>/files.txt`) | PLAY with FUSIONFIX = JKIV | JKIV's FusionFix; with the player's own, only its frame limit is set to Off (cfg backed up to `System/backup/<g>/fusionfix-cfg/`) |
| `System/games/<g>/{settings.ini,install.txt,import-wait.txt}` | settings, install, save import | the player's choices; the install record; the one-time "save once first" marker |
| the game's save folder | PLAY with saves in `Import/<G>` | each `SGTA*` save goes next to the newest save; one it replaces is kept in `System/backup/<g>/<stamp>/saves/` |
| `System/backup/<g>/set-aside/<path>[.N]`, `System/games/<g>/set-aside.txt` | PLAY, RE-APPLY (r14) | the plugins that stop the game on PS4 (`SET_ASIDE_ROOT` / `SET_ASIDE_PLUGINS` in `jkiv_app.c`, exactly what the tester's full pack loads beyond our working VC run: `IVSDKDotNet.asi` in the game folder; `plugins/` discord_rpc.asi, libssp-0.dll, ZMenuIV.asi, GTAIV.XboxRainDroplets.asi, VolumetricLights.asi, V-Handling.asi, ScriptHook.dll, ScriptHookHook.dll, bass.dll; any letter case) are moved there, never deleted, one journal line each; the first PLAY that moves any shows MODS SET ASIDE and stops; GAME FOLDER shows the count; REMOVE JKIV PATCHES moves them back (a path that has a file again keeps its copy aside) |
| `System/prefixes/<g>.old-rebuild-<stamp>` | FRESH WINE SETUP | the previous prefix (saves carried over); only the newest one is kept |
| `System/state/{active.txt,logcheck.txt,starting}` | PLAY | the game being started; the log self-check; the start marker (cleared at the first frame) |
| `Logs/*`, `Logs/support/<stamp>/`, `<usb>/...` | LOGS & SUPPORT | the game's logs (logs on only); the support bundle with `MANIFEST.txt` |

RE-PATCH: RE-APPLY JKIV PATCHES puts our files back; FRESH WINE SETUP makes a new prefix (saves kept); REMOVE JKIV PATCHES takes our files out of the game folder and restores the player's own (vcfast and the FusionFix cfg). Each asks first.

## Build

1. `launcher/tools/bake_assets.sh OUTDIR` writes `jk_font.h` and `jk_font_data.c`.
2. The title compiles `launcher/src/*.c` and the font, C11 with `-D_DEFAULT_SOURCE`; `build_title.sh` copies TweetNaCl to `src/tweetnacl/` (included by `jk_ed25519.c`, not compiled on its own).
3. No threads, no `getenv`, no `statvfs` (free space comes from the title).

Not tested on hardware unless a console report says so; the host tests cover the logic and the screens.
