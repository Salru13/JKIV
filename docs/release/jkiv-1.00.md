# JKIV 1.00: Official Build

| Item | Value |
|---|---|
| Package | `JKIV-1.00.pkg` (IV0000-JKIV00001_00-JKIV000000000001), 888,602,624 bytes |
| PKG sha256 | `e3d955322e689c75c725e6d26b5427251919f07fb0743e442988c034fe446cb8` |
| Built from | launcher commit `0637f81` (internal build id `JKIV 1.00 r19`) |
| `jkiv-files/release.txt` | `0d37585b82927c696bcb42c5bf7bcc3b79740e3b28c7a5b30e0b8e662e12172c` (1712 files) |
| `jkiv-files/release.sig` | Ed25519, 64 bytes (sha256 `967b133b…`), key ID `AC6DB37B` (public key in `jkiv/launcher/src/jk_release_key.h`) |

How it was signed:
- The owner signed `release.txt` himself, with the offline release key and his own passphrase.
- The build verified the signature against the public key ("Signature Verified Successfully"), and the launcher's own check on the package mirror gave `official files=1709 changed=0`.

What it is: the content of 1.00 r12 (see `jkiv-1.00-r12.md`), unchanged, plus the Official Build signature.
Against r12, exactly four package files differ: `sce_module/relocated_wine_app.prx` (the launcher: signature check, badge, About), `docs/README.md`, and the two new files `jkiv-files/release.txt` and `jkiv-files/release.sig`.
Client `0271c3ce`, native server `040b55db`, vcfast, Wine runtime, Vulkan driver, FusionFix and the shader caches are byte-identical to r12.

The launcher shows only "JKIV 1.00"; the build id is written to the log and the support bundle.

## Update (internal r14): mods that cannot run on PS4 are set aside

The first outside test showed Vice City Nextgen stopping before its first picture when the full VC Nextgen/VCANGE plugin pack is in the game folder: `IVSDKDotNet.asi` needs .NET (not available) and `discord_rpc.asi` crashes in the network library.
At PLAY and RE-APPLY JKIV PATCHES the launcher now moves exactly these files to `/data/JKIV/System/backup/<game>/set-aside/` (never deleted; REMOVE JKIV PATCHES puts them back) and says so once:
root `IVSDKDotNet.asi`; `plugins/` `discord_rpc.asi`, `libssp-0.dll`, `ZMenuIV.asi`, `GTAIV.XboxRainDroplets.asi`, `VolumetricLights.asi`, `V-Handling.asi`, `ScriptHook.dll`, `ScriptHookHook.dll`, `bass.dll`.
This makes the folder match the tested setup (FusionFix, IVTweaker, XLivelessAddon, ZolikaPatch, xlive.dll).
Against r13 only the launcher (`relocated_wine_app.prx`), `docs/README.md` and the release files differ; the 1709 signed files are otherwise byte-identical to r12/r13.
The previous r13 package (sha256 `c19b2528…`) is tagged `v1.00-r13`.
The r14 package (sha256 `60c5c7ab…`) is tagged `v1.00-r14`.

## Update (internal r15): game folders open for FTP

The launcher made `/data/JKIV` and its folders as its own user with mode 755, so an FTP client could not upload, rename or delete files in `GTAIV`, `VC` or `plugins`.
At start, after PLAY and after REPAIR the launcher now sets mode 777 on `/data/JKIV`, each game folder and its `plugins/`, `Import/` (and its per-game folders) and `Logs/`.
Links are never followed, files are not touched, and `System/` stays the launcher's own.
Against r14 only the launcher (`relocated_wine_app.prx`) and the release files differ.
The r15 package (sha256 `b06ff966…`) is tagged `v1.00-r15`.

## Update (internal r16): even frame delivery in the 60 entry

In the 60 entry the native server's pacer only observed (`60o`), so frames of about 25 ms were shown for 16.7 and 33.3 ms in turn, and in light views the flip queue filled and drained in bursts. Players saw this as hiccups and short freezes, worst in water, open views and at the New Game start.
The 60 entry now uses the holding pacer `DXVK_PS4_PACE=60v/4000/12/2/4/5000`: each frame is held to whole vblanks, 60 where the frame fits, otherwise an even 30.
On the test console, even frame pairs rose from 23-85 % to 97-100 % in city, water and open views, and from about 500 bursts per minute to about 2 at the New Game start. The 30 entry is unchanged.
Against r15 only `jkiv-files/engines/std-38/engine.ini`, the launcher (`relocated_wine_app.prx`, build id) and the release files differ.

## Update (internal r17): cheat menu, fewer freezes in GTA IV, smoother VC intro film, one frame mode

- **JKIV Cheat Menu** in both games (L3+R3 while playing; SETTINGS > CHEAT MENU, off by default): Player, Weapons, Vehicles (spawn by class with each game's own vehicle names), Teleport, World and the game's phone cheats. GTA IV style; pink in Vice City Nextgen. Phone-cheat items count as cheats in the game's stats, like the phone.
- **GTA IV 1.0.8.0: fewer freezes in the city** (vcfast PHYSHELP, OVERLAPREAD, LOADALL): on the test console freezes of 50 ms or more fell from 3.3-4.4 to 0.3-0.6 per minute, even frame pairs rose from about 96.5 % to 98.5 %.
- **Vice City Nextgen intro film**: decoding no longer waits in lock-step with the renderer (MOVIEPIPE): about 20 instead of 13 FPS, still in sync with the sound.
- **One frame mode**: 60 where the frame fits, otherwise an even 30, automatic. The FRAME RATE setting is gone; a saved 30 setting moves to this mode.
- **GTA IV 1.0.8.0 is the supported version**, shown clearly; other versions (e.g. the Complete Edition) are not supported, but PLAY never blocks them.
- **Laid on at PLAY** in both game folders, with a backup of any different file of the player's (REMOVE JKIV PATCHES restores it): vcfast, Ultimate ASI Loader as `xlive.dll`, XLivelessAddon (`.ini` only if the player has none) and JKIV's FusionFix (the player's FusionFix settings stay). A second ASI loader under another name is set aside so plugins do not load twice. The first time XLivelessAddon goes in, existing saves are copied into `Profiles/`.
- **Plugin warning**: plugins that crash on the PS4 (ScriptHook, ZMenuIV, discord_rpc, .NET plugins) are listed on the home screen.
Against r16: the launcher (`relocated_wine_app.prx`), `jkiv-files/engines/std-38/` (engine.ini, vcfast-iv.asi 126f8fe3, vcfast-vc.asi a4ff9abd, new xlive.dll f8a9852c, XLivelessAddon.asi 97a750da, XLivelessAddon.ini f4bf6e40), the licences, `docs/README.md` and the release files. Client, server, Wine runtime, Vulkan driver and FusionFix are unchanged.
The r16 package (sha256 `956c68fd…`) is tagged `v1.00-r16`.

## Update (internal r18): calmer home screen

The home screen no longer lists plugins in red: plugins that only sit in the folder do no harm, and the known crashers are set aside at PLAY by themselves (GAME FOLDER shows what was set aside, as plain information). The FusionFix page no longer says an ASI loader is missing when JKIV lays it on at PLAY.
Against r17 only the launcher (`relocated_wine_app.prx`), `docs/README.md` and the release files differ.
The r17 package (sha256 `a95f8148…`) is tagged `v1.00-r17`.

## Update (internal r19): a fresh Vice City Nextgen pack works like the tested one

Every Vice City Nextgen zip ships an old `dsound.dll` ASI loader and `IVLodLights.asi` in the game folder. Beside JKIV's ASI loader the old one made FusionFix show "Old dsound.dll detected" and could load plugins twice. PLAY now sets both aside like the other unsupported files (never deleted; REMOVE JKIV PATCHES puts them back), so a freshly extracted VC + VCANGE folder ends up exactly like the tested console folder.
Against r18 only the launcher (`relocated_wine_app.prx`), `docs/README.md` and the release files differ.
The r18 package (sha256 `9a2b7d82…`) is tagged `v1.00-r18`.
