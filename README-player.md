# JKIV 1.01

Play your own PC copy of **GTA IV 1.0.8.0** (left side) and **Vice City Nextgen** (right side) on a PS4 with GoldHEN.
JKIV is a fan project, not made by or affiliated with the publisher of the games; it contains no game files.
Use only copies you own. The official release is at github.com/Salru13/JKIV: its launcher shows
"Official Build by XxXJoker13XxX" top right. Any other copy shows "Unofficial build", and SETTINGS > ABOUT says why.

## You need

- A PS4 with **GoldHEN** running, and a way to copy files to it (GoldHEN's FTP server or a USB drive).
- **Left:** your **GTA IV 1.0.8.0** PC folder: the tested version, with the extra patches. Older 1.0.x versions start
  with the general patches. JKIV is made for GTA IV 1.0.8.0: other versions (e.g. the **Complete Edition**) are
  not supported, but PLAY never blocks them; the home screen says so. GTA IV 1.0.8.0 needs an ASI loader (`xlive.dll`) and XLivelessAddon
  (`plugins/XLivelessAddon.asi` + `.ini`): PLAY lays JKIV's copies on (Ultimate ASI Loader as `xlive.dll`, XLivelessAddon with
  the stock VCANGE ini), like the extra patches: a different file of yours is backed up under `/data/JKIV/System/backup/`
  first, and REMOVE JKIV PATCHES puts it back exactly (this includes an older XLiveless `xlive.dll`, which UAL
  replaces). Your own `XLivelessAddon.ini` is kept. A second Ultimate ASI Loader under another name the game loads
  (e.g. `dinput8.dll`, `version.dll`) would load every plugin twice: PLAY sets it aside, REMOVE JKIV PATCHES puts it
  back. The first time XLivelessAddon goes in, your saves from the Windows side are copied into `Profiles/` (the
  originals stay). JKIV's FusionFix is laid on the same way at PLAY (SETTINGS > FUSIONFIX > USE MINE keeps yours);
  your `GTAIV.EFLC.FusionFix.cfg` settings stay. With XLivelessAddon, GTA IV keeps its saves in the game folder under `Profiles/`, and
  imported saves go there too.
- **Right:** a GTA IV **1.0.8.0** folder with **Vice City Nextgen** and **VCANGE 7.0.1** applied (run its cleanup
  first). It needs the `update` folder; PLAY lays JKIV's ASI loader (`xlive.dll`) and XLivelessAddon on (the pack's
  copies are the same files; a different one is backed up first and REMOVE JKIV PATCHES puts it back).
  Some plugins of the full pack do not run on PS4 and stop the game before its first picture: IVSDKDotNet.asi, the old
  `dsound.dll` ASI loader and IVLodLights.asi (in the game folder) and, in `plugins/`, discord_rpc.asi, libssp-0.dll, ZMenuIV.asi, GTAIV.XboxRainDroplets.asi,
  VolumetricLights.asi, V-Handling.asi, ScriptHook.dll, ScriptHookHook.dll and bass.dll. PLAY moves them (never deletes them) to
  `/data/JKIV/System/backup/<game>/set-aside/` and says which; SETTINGS > RE-PATCH > REMOVE JKIV PATCHES puts them back.
  IVTweaker.asi (VC needs it), ZolikaPatch, XLivelessAddon and FusionFix stay. In `ZolikaPatch.ini` PLAY sets
  `BikeFeetFix` to 0 (FusionFix makes the same fix, and both at once can close the game while it starts) and
  `NoPhysicsSleep` to 0: wrecks and debris come to rest as in the original game, instead of costing time as long as they
  are near you. REMOVE JKIV PATCHES gives both your own values again.

## Install

1. Install the `.pkg` with GoldHEN's package installer. A newer JKIV installs over the old one.
2. Open JKIV once. It makes `/data/JKIV/` with `GTAIV`, `VC`, `Import`, `System` and `Logs`. Close it.
3. Copy your games. `GTAIV.exe` must be directly in the folder:
   - GTA IV into `/data/JKIV/GTAIV`
   - Vice City Nextgen into `/data/JKIV/VC`
4. Open JKIV, choose a side with left / right, press PLAY. The first PLAY of each side sets up its Windows files
   (a few minutes); later starts go straight in.

```
/data/JKIV/
├── GTAIV/      <- your GTA IV folder (GTAIV.exe here)
├── VC/         <- your Vice City Nextgen folder (GTAIV.exe here)
├── Import/     <- GTAIV/ and VC/: put your own saves here, they go in at the next PLAY
├── System/     <- made by JKIV (Windows files, settings, backups): do not edit
└── Logs/       <- logs and support bundles
```

## Settings (per game)

Frame pacing: 60 where possible, otherwise an even 30 (automatic). There is no frame rate choice.

| Setting | What it does |
|---|---|
| CHEAT MENU (L3+R3) | the JKIV Cheat Menu in both games (press L3 and R3 together while you play); **off** by default |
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
- **GTAIV.exe is one folder too deep:** your copy made a folder inside the folder. Move everything in it one level up.
- **"Game settings repaired" at PLAY:** a power cut or a crash had damaged a settings file of the Windows part. JKIV put a
  fresh copy in and keeps the damaged one in `/data/JKIV/System/backup/<game>/registry/`. Press PLAY again; your saves and
  JKIV settings are not affected.
- **"The disk may be full" at PLAY:** JKIV could not write its files, and the game was not started. Free some space, then
  press PLAY again.
- **You copied the game folder in again:** just press PLAY. JKIV looks at the folder each time and puts its own files back.
- **The game didn't start:** turn on logs in LOGS & SUPPORT, start once more, then save a support bundle and send it.
- What JKIV changes in your game folder: `vcfast.asi` (the extra patches, 1.0.8.0 only), `xlive.dll` and
  `plugins/XLivelessAddon.asi` + `.ini` (1.0.8.0 only), JKIV's FusionFix files
  (unless you chose USE MINE), two FusionFix settings at PLAY (`FpsLimitPreset` = Off and `GraphicsAPI` = 0, the D3D9 path),
  two values in `ZolikaPatch.ini` (Vice City Nextgen, see above), and the saves you import. Anything it replaces is
  backed up under `/data/JKIV/System/backup/` first; SETTINGS > RE-PATCH >
  REMOVE JKIV PATCHES puts your own files back.
