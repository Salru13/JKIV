# JKIV

Play your own PC copies of **GTA IV** and **Vice City Nextgen** on a PS4: two games in one launcher, **60 FPS where possible, otherwise an even 30 (automatic)**, an in-game cheat menu, with our own Wine runtime and a native DXVK renderer.

[![release](https://img.shields.io/github/v/release/Salru13/JKIV)](https://github.com/Salru13/JKIV/releases/latest)
[![downloads](https://img.shields.io/github/downloads/Salru13/JKIV/total?label=downloads&cacheSeconds=1800)](https://github.com/Salru13/JKIV/releases)
[![visits](https://hits.sh/github.com/Salru13/JKIV.svg?label=visits)](https://hits.sh/github.com/Salru13/JKIV/)
![platform](https://img.shields.io/badge/platform-PS4%20(homebrew)-0070d1)
![license](https://img.shields.io/badge/launcher-LGPL--2.1--or--later-blue)

![JKIV home](docs/launcher/screens/1-neon-rain-home-vc.jpg)

JKIV is a PS4 app with its own launcher, a Wine runtime for the console and a native DXVK renderer. You bring the games; JKIV checks your folders, sets them up on the console and starts them. JKIV ships **no game files and no Rockstar files**. This repository holds the source of the launcher, the title build, the Wine runtime changes and the licence texts shipped in the package. Player guide: [README-player.md](README-player.md).

## Where everything goes

```
/data/JKIV/                       <- made by JKIV at its first start (capital letters)
├── GTAIV/                        <- LEFT side: your GTA IV PC folder
│   ├── GTAIV.exe                 <- directly in GTAIV, not in a folder inside it
│   └── (all the other game files and folders)
├── VC/                           <- RIGHT side: GTA IV 1.0.8.0 + Vice City Nextgen + VCANGE 7.0.1
│   ├── GTAIV.exe                 <- directly in VC
│   ├── xlive.dll                 <- the ASI loader (required)
│   ├── update/                   <- required
│   └── (all the other game files and folders)
├── Import/
│   ├── GTAIV/                    <- drop your own GTA IV saves here
│   └── VC/                       <- drop your own Vice City Nextgen saves here
├── System/                       <- made by JKIV (Windows files, settings, backups): do not edit
└── Logs/                         <- logs and support bundles
```

1. **Install the PKG** with your homebrew PKG installer. A newer JKIV installs over the old one.
2. **Open JKIV once.** It makes `/data/JKIV/` with `GTAIV`, `VC`, `Import`, `System` and `Logs`. Close JKIV. Do not make these folders yourself: the names are case-sensitive.
3. **Copy your games** over FTP or from a USB drive: GTA IV into `/data/JKIV/GTAIV`, Vice City Nextgen into `/data/JKIV/VC`. `GTAIV.exe` must be directly in each folder.
4. **Open JKIV, choose a side with left / right, press PLAY.** The first PLAY of each side sets up its Windows files (about a minute); later starts go straight in.

## Requirements

| What | Details |
|---|---|
| Console | A **jailbroken PS4** with GoldHEN that can install homebrew PKGs. Tested on a base / Slim PS4. |
| GTA IV (left) | Your own **GTA IV 1.0.8.0** PC folder: JKIV is made for this version. Other versions (e.g. the Complete Edition) are not supported, but PLAY never blocks them. JKIV lays on the ASI loader (`xlive.dll`, Ultimate ASI Loader), XLivelessAddon, FusionFix and vcfast; anything of yours it replaces is backed up first. |
| Vice City Nextgen (right) | A GTA IV **1.0.8.0** folder with **Vice City Nextgen** and **VCANGE 7.0.1** applied (run its cleanup first), with the `update` folder. JKIV lays on the ASI loader, XLivelessAddon, FusionFix and vcfast the same way. |
| Copying | FTP to `/data/JKIV/` or a USB drive. |

Use only copies you own. JKIV does not include the games.

## Download

Get the `.pkg` from the [Releases](https://github.com/Salru13/JKIV/releases) page (only there).

## The launcher: PLAY, SETTINGS, HELP

| Screen | What it does |
|---|---|
| **PLAY** | Starts the chosen game. The first PLAY of a side sets up its Windows files. |
| **SETTINGS** | Per game: CHEAT MENU, SHOW FPS / MS, FUSIONFIX, LOGS & SUPPORT, GAME FOLDER, RE-PATCH. |
| **HELP** | Eight pages: where the games and saves go, what each setting does, what to do when something goes wrong. |

| Setting | What it does |
|---|---|
| CHEAT MENU (L3+R3) | The JKIV Cheat Menu in both games: press L3 and R3 together while you play. **Off** by default. |
| SHOW FPS / MS | The frame rate and frame time in the top right corner. |
| FUSIONFIX | Use JKIV's FusionFix (4.0.5) or keep your own. JKIV sets the FusionFix frame limit to Off at PLAY (JKIV paces the game). |
| LOGS & SUPPORT | Turn logs on, clear them, or save a support bundle (`/data/JKIV/Logs/support/`, and a USB drive if one is in). |
| GAME FOLDER | What JKIV found and what is still missing. |
| RE-PATCH | **RE-APPLY JKIV PATCHES** (puts back JKIV's files if one is missing or changed), **FRESH WINE SETUP** (a new Wine setup for this game if it won't start or acts strange; saves are kept), **REMOVE JKIV PATCHES** (takes JKIV's files out of the game folder and puts your own back). Each one asks first. |

![Settings](docs/launcher/screens/1-neon-rain-settings.jpg)

## Your saves

- **To use your own saves:** start the game once and save once in the game. Then copy your save files (`SGTA4...`) to `/data/JKIV/Import/GTAIV` or `/data/JKIV/Import/VC` and press PLAY. JKIV puts them next to your newest save, keeps a copy of any save it replaces under `/data/JKIV/System/backup/`, empties Import and shows "Imported N saves".
- **Where they live:** plain GTA IV keeps saves on its Windows side, `/data/JKIV/System/prefixes/gtaiv/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/user_<id>/`. With XLivelessAddon (as in VCANGE) they are in the game folder under `Profiles/`, for example `/data/JKIV/VC/Profiles/`.
- **To take saves out:** copy them from those folders with FTP.

![Help: saves](docs/launcher/screens/help-6.jpg)

## Official builds and verification

Packages from the [Releases](https://github.com/Salru13/JKIV/releases) page are signed by XxXJoker13XxX. The launcher checks the signature and shows **Official Build by XxXJoker13XxX** in the top right corner. Any other package shows **Unofficial build**, and a signed package whose files were changed shows **CHANGED FILES**. The badge never changes what the launcher or the games do.

## FAQ

### Where does my game go?
GTA IV into `/data/JKIV/GTAIV`, Vice City Nextgen into `/data/JKIV/VC`, with `GTAIV.exe` directly in each folder. `/data/JKIV/GTAIV/Grand Theft Auto IV/GTAIV.exe` is one folder too deep.

### "Game not found"
Check the folder name and that `GTAIV.exe` is directly in it. Two folders with the same name in other letter case (`GTAIV` and `gtaiv`): keep one.

### Frame rate
There is one frame mode: 60 FPS where the frame fits, otherwise an even 30, chosen automatically every frame. There is no frame rate setting.

### My saves do not show up
Save once in the game first, then put your saves in Import and press PLAY. If there is no save yet, JKIV tells you so and keeps them in Import.

### The game didn't start
Turn on logs in **LOGS & SUPPORT**, start once more, then save a support bundle and send it.

### "N mods set aside (not supported on PS4)"
Some plugins from the full Vice City Nextgen / VCANGE pack cannot run on the PS4 and stop the game before its first picture. At PLAY, JKIV moves only these files out of the game folder, if they are there, to `/data/JKIV/System/backup/<game>/set-aside/` (nothing is deleted): `IVSDKDotNet.asi`, and in `plugins/`: `discord_rpc.asi`, `libssp-0.dll`, `ZMenuIV.asi`, `GTAIV.XboxRainDroplets.asi`, `VolumetricLights.asi`, `V-Handling.asi`, `ScriptHook.dll`, `ScriptHookHook.dll`, `bass.dll`. Vice City keeps what it needs (`IVTweaker`, `ZolikaPatch`, `XLivelessAddon`, FusionFix). **SETTINGS → RE-PATCH → REMOVE JKIV PATCHES** puts them back.

### The game acts strange or won't start any more
**SETTINGS → RE-PATCH → FRESH WINE SETUP** makes a new Wine setup for that game. Your saves are kept.

### What does JKIV change in my game folder?
`vcfast.asi` (the extra patches, 1.0.8.0 only), `xlive.dll` and `plugins/XLivelessAddon.asi` (+ `.ini` only if you have none), JKIV's FusionFix files (SETTINGS > FUSIONFIX > USE MINE keeps yours; your FusionFix settings stay), two FusionFix settings at PLAY (`FpsLimitPreset` = Off and `GraphicsAPI` = 0, the D3D9 path) and the saves you import. Anything it replaces is backed up under `/data/JKIV/System/backup/` first. **RE-PATCH → REMOVE JKIV PATCHES** puts your own files back.

## Support

Bugs and questions: [Issues](https://github.com/Salru13/JKIV/issues). Please attach a support bundle (**LOGS & SUPPORT → Save support bundle**).

If you like the work: [Ko-fi](https://ko-fi.com/jokerx13).

## Repository layout

| Folder | What |
|---|---|
| `jkiv/launcher/` | The JKIV launcher: PLAY, SETTINGS, HELP, RE-PATCH, save import, the release badge, with tests |
| `jkiv/title/` | How the title is built and how the package is made |
| `jkiv/engines/` | `engine.ini` (frame rate, pacing, per-game settings) and the Wine profiles |
| `runtime/jkiv-wine/` | Our Wine runtime changes (memory decommit keep, fast waits) and their host tests |
| `engine/`, `tools/jkiv_rt/` | How the prod D3D9 client and native renderer are built |
| `docs/release/` | Release notes: what each release is built from, with checksums |
| `LICENSES/` | The licence texts shipped in the package |

## Building

The package is built on Linux (WSL) with the PS4 toolchain, from `jkiv/title/make_pkg.sh`. It needs the Wine runtime build, the native renderer build and the PS4 SDK package tool, which are not part of this repository. `docs/release/` lists the exact inputs and checksums of each release.

## Licence

The launcher and the other code in this repository: **LGPL-2.1-or-later**. Native DXVK (`dxvknative.prx` and the `d3d9.dll` client): free to use with credit, "Native DXVK by XxXJoker13XxX". See [LICENSE](LICENSE), [LICENSES.md](LICENSES.md) and [THIRD_PARTY.md](THIRD_PARTY.md).

## Credits

JKIV by **XxXJoker13XxX**. It stands on the work of the Wine, DXVK and Mesa projects, the PS4 Wine port, ThirteenAG's FusionFix, and the authors of Vice City Nextgen and VCANGE. Everyone is named in [CREDITS.md](CREDITS.md).

"Native DXVK by XxXJoker13XxX".

## Disclaimer

JKIV is an unofficial fan project. It is not made by, endorsed by or affiliated with Rockstar Games or Take-Two Interactive. Grand Theft Auto IV is a trademark of its owners. Use only game copies you own.
