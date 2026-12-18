# JKIV 1.00: Official Build

| Item | Value |
|---|---|
| Package | `JKIV-1.00.pkg` (IV0000-JKIV00001_00-JKIV000000000001), 885,719,040 bytes |
| PKG sha256 | `956c68fdd6472f1e441e7c796d509bd4298e40d7b8143449f597cf03d4f6097b` |
| Built from | launcher commit `df50afe` (internal build id `JKIV 1.00 r16`) |
| `jkiv-files/release.txt` | `256d1850b4d8e3c9c3eb704d748e3de7dbbc8553175c7856bb706f4b11cefed3` (1709 files) |
| `jkiv-files/release.sig` | Ed25519, 64 bytes (sha256 `49a70410…`), key ID `AC6DB37B` (public key in `jkiv/launcher/src/jk_release_key.h`) |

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
