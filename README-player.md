# JKIV 1.00

Play your own PC copy of **GTA IV** (left side) and **Vice City Nextgen** (right side) on a PS4 with GoldHEN.
JKIV is a fan project, not made by or affiliated with the publisher of the games; it contains no game files.
Use only copies you own. The official release is at github.com/Salru13/JKIV: its launcher shows
"Official Build by XxXJoker13XxX" top right. Any other copy shows "Unofficial build", and SETTINGS > ABOUT says why.

## You need

- A PS4 with **GoldHEN** running, and a way to copy files to it (GoldHEN's FTP server or a USB drive).
- **Left:** your GTA IV PC folder. Every version starts; **1.0.8.0** is the tested, recommended version and gets
  the extra patches. Other versions (also the Complete Edition) run with the general patches.
- **Right:** a GTA IV **1.0.8.0** folder with **Vice City Nextgen** and **VCANGE 7.0.1** applied (run its cleanup
  first). It needs the ASI loader (`xlive.dll`) and the `update` folder.
  Some plugins of the full pack do not run on PS4 and stop the game before its first picture: IVSDKDotNet.asi (in the
  game folder) and, in `plugins/`, discord_rpc.asi, libssp-0.dll, ZMenuIV.asi, GTAIV.XboxRainDroplets.asi,
  VolumetricLights.asi, V-Handling.asi, ScriptHook.dll, ScriptHookHook.dll and bass.dll. PLAY moves them (never deletes them) to
  `/data/JKIV/System/backup/<game>/set-aside/` and says which; SETTINGS > RE-PATCH > REMOVE JKIV PATCHES puts them back.
  IVTweaker.asi (VC needs it), ZolikaPatch, XLivelessAddon and FusionFix stay.

## Install

1. Install the `.pkg` with GoldHEN's package installer. A newer JKIV installs over the old one.
2. Open JKIV once. It makes `/data/JKIV/` with `GTAIV`, `VC`, `Import`, `System` and `Logs`. Close it.
3. Copy your games. `GTAIV.exe` must be directly in the folder:
   - GTA IV into `/data/JKIV/GTAIV`
   - Vice City Nextgen into `/data/JKIV/VC`
4. Open JKIV, choose a side with left / right, press PLAY. The first PLAY of each side sets up its Windows files
   (about a minute); later starts go straight in.

```
/data/JKIV/
├── GTAIV/      <- your GTA IV folder (GTAIV.exe here)
├── VC/         <- your Vice City Nextgen folder (GTAIV.exe here)
├── Import/     <- GTAIV/ and VC/: put your own saves here, they go in at the next PLAY
├── System/     <- made by JKIV (Windows files, settings, backups): do not edit
└── Logs/       <- logs and support bundles
```

## Settings (per game)

| Setting | What it does |
|---|---|
| FRAME RATE | **Up to 60 FPS** (the default: as fast as the PS4 allows, up to 60) or **30 FPS lock** (a steady 30) |
| SHOW FPS / MS | the frame rate and frame time in the top right corner |
| FUSIONFIX | use JKIV's FusionFix or keep your own; JKIV sets the FusionFix frame limit to Off at PLAY (JKIV paces the game) |
| LOGS & SUPPORT | turn logs on, clear them, or save a support bundle (`/data/JKIV/Logs/support/`, and a USB drive if one is in) |
| GAME FOLDER | what JKIV found and what is still missing |
| RE-PATCH | **RE-APPLY JKIV PATCHES** (puts back JKIV's files if one is missing or changed), **FRESH WINE SETUP** (a new Wine setup for this game if it won't start or acts strange; saves are kept), **REMOVE JKIV PATCHES** (takes JKIV's files out of the game folder and puts your own back). Each one asks first. |

## Your saves

- Saves are the files named `SGTA4...`. Plain GTA IV keeps them on its Windows side:
  `/data/JKIV/System/prefixes/gtaiv/drive_c/users/jkivhost/AppData/Local/Rockstar Games/GTA IV/savegames/user_<id>/`.
  With XLivelessAddon (as in VCANGE) they are in the game folder, under `Profiles/` (for example `/data/JKIV/VC/Profiles/`).
- **To use your own saves:** copy them to `/data/JKIV/Import/GTAIV` (or `/data/JKIV/Import/VC`) and press PLAY. JKIV puts
  them next to your newest save (save once in the game first), keeps a copy of any save it replaces under
  `/data/JKIV/System/backup/`, empties Import and shows "Imported N saves".
- **To take saves out:** copy them from the folders above with FTP.

## If something goes wrong

- **Game not found:** check the folder name and that `GTAIV.exe` is directly in it. Two folders with the same name
  in other letter case (`GTAIV` and `gtaiv`): keep one.
- **The game didn't start:** turn on logs in LOGS & SUPPORT, start once more, then save a support bundle and send it.
- What JKIV changes in your game folder: `vcfast.asi` (the extra patches, 1.0.8.0 only), JKIV's FusionFix files when
  you choose them, two FusionFix settings at PLAY (`FpsLimitPreset` = Off and `GraphicsAPI` = 0, the D3D9 path), and
  the saves you import. Anything it replaces is backed up under `/data/JKIV/System/backup/` first; SETTINGS > RE-PATCH >
  REMOVE JKIV PATCHES puts your own files back.
