# JKIV 1.00: Official Build

| Item | Value |
|---|---|
| Package | `JKIV-1.00.pkg` (IV0000-JKIV00001_00-JKIV000000000001), 885,719,040 bytes |
| PKG sha256 | `60c5c7ab2b29b7b17bf0230922f8752ac0bee2d8a013800930832f4101fc37b7` |
| Built from | launcher commit `89fbf99` (internal build id `JKIV 1.00 r14`) |
| `jkiv-files/release.txt` | `bfc65cfe2cb3a67d2c4576a428e27df49095148a4dbecfc19edd70a19a86d23e` (1709 files) |
| `jkiv-files/release.sig` | Ed25519, 64 bytes (sha256 `733e46a9…`), key ID `AC6DB37B` (public key in `jkiv/launcher/src/jk_release_key.h`) |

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
