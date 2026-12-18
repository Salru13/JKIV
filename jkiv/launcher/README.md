# JKIV launcher

The front end of JKIV: **GTA IV** (left) and **Vice City Nextgen** (right) on a PS4 with GoldHEN, both run by the Wine title with the native DXVK server. Players bring their own PC game folders; the package never ships game files. Official release: https://github.com/Salru13/JKIV.

The launcher is UI and file logic only. It calls no PS4 API and does not touch Wine, DXVK or the game; the title plugs it in through one table of service callbacks (`JkivServices`, `jkiv_run`; see `INTEGRATION.md`). Screens: HOME (PLAY, SETTINGS, HELP), SETTINGS (SHOW FPS / MS, CHEAT MENU (L3+R3), FUSIONFIX, LOGS & SUPPORT, GAME FOLDER, RE-PATCH, ABOUT; r17 has one frame mode, the engine set's `[fps60]` hold entry, so FRAME RATE is hidden by `[cap] fps30 = 0`), HELP (8 pages), the first-start setup, messages and "the game didn't start". Every screen carries the release badge top right ("Official Build by XxXJoker13XxX" only for the signed release, else "Unofficial build") and only the version, `JKIV 1.00`, bottom right; the internal build id (`JKIV 1.00 r13`) goes to the logs and the support bundle only.

Design: `docs/launcher/JKIV-design.md`. Player page: `docs/launcher/JKIV-README-player.md` (shipped as `docs/README.md`). Art previews: `docs/launcher/art-previews/`.

## Layout

| Path | What |
|---|---|
| `src/jkiv_app.*` | The seam to the title (`JkivServices`, `JkivDecision`), the model, the state machine: game detection, first-start install, PLAY (compose the profile, put our files in place), RE-PATCH, save import, FusionFix choice, logs and the support bundle. |
| `src/jkiv_screens.c`, `jk_strings.h` | The screens as pure drawing from the model; every player-visible text. |
| `src/jkiv_engine.*` | The engine set (`jkiv-files/engines/<set>/engine.ini`): pure data, sections applied in order (`[common]`, `[game.<g>]`, tier, fps, `[cheats.on]` when the cheat menu is ON, hud, logs; the last value wins). `[cap]` switches rows and installs: `fps30`, `fps60`, `fps_hud`, `logs`, `cheats`, `asi_loader` (r17: put `xlive.dll` = Ultimate ASI Loader and `plugins/XLivelessAddon.asi` + `.ini` into a GTA IV 1.0.8.0 folder that lacks them, journaled, never over a player's file). |
| `src/jkiv_game.*` | The two game folders and what `GTAIV.exe` is (version, recommended 1.0.8.0, VC requirements). Read only. |
| `src/jk_seed.*` | The Wine prefix seed: a pinned index plus content-addressed objects, copied and checked into `System/prefixes/<g>`. |
| `src/jk_release.*`, `jk_ed25519.*`, `jk_release_key.h` | The Official Build badge: Ed25519 over `jkiv-files/release.txt` (TweetNaCl, `third_party/tweetnacl`, public domain), then every listed file by SHA-256. The public key is the owner's release key; the private key is never in this repository or any build. |
| `src/jk_support.*`, `jk_session.*` | The support bundle (`/data/JKIV/Logs`, and a USB drive), the launcher log, the "game didn't start" marker. |
| `src/jk_ui.*`, `jk_art.*`, `jk_loader.*` | Software renderer (BGRX frame), our own art in code, the loader shown until the game's first frame. |
| `src/jk_fs.*`, `jk_sha256.*`, `jk_host.*` | Atomic, verified file helpers; SHA-256; host helpers the title uses (free space, USB, wall time). |
| `tools/bake_font.c`, `tools/bake_assets.sh` | Bake the Ubuntu Sans glyph atlases into `build/gen` (not committed). |
| `tools/make_seed.py` | Builds `jkiv-files/seed/` from a clean Wine prefix. |
| `assets/` | `CREDITS.txt` (shipped as `jkiv-files/about/CREDITS.txt`), the Ubuntu Sans fonts and their licence. |
| `third_party/tweetnacl/` | TweetNaCl (public domain), used only for `crypto_sign_open`; two local changes, see its README. |
| `tests/` | Host tests (C under ASan + UBSan, then the `.py` tests). |

## Build and test (WSL)

```bash
launcher/tests/run.sh                 # everything
launcher/tests/run.sh test_jkiv       # one test
JK_ART_PREVIEW=<dir> launcher/tests/run.sh test_jkiv   # previews: home, settings, RE-PATCH, About in the three release states, every HELP page
```

The title and the package: `jkiv/title/README.md` (`build_title.sh`, then `make_pkg.sh` in two steps: A stages the package and writes `release.txt` for the owner to sign, B verifies the signature and packs).

## Licence

Our code: LGPL-2.1-or-later. The font: Ubuntu Font Licence 1.0 (`assets/font/LICENCE.txt`). TweetNaCl: public domain. The package's licence texts: `jkiv/title/licenses/` (shipped in `licenses/`).
