# Third-party components

JKIV runs GTA IV and Vice City Nextgen (PC) on the PS4 through the components below. Full licence texts are in `LICENSES/`. Where to get the source for each component is listed in `SOURCES.txt`.

The JKIV launcher and the other code in this repository are LGPL-2.1-or-later (Copyright 2026 XxXJoker13XxX and contributors). Our native DXVK (`dxvknative.prx` and the `d3d9.dll` client) is free to use with credit ("Native DXVK by XxXJoker13XxX"). Both are described in `LICENSE`.

The games are not part of JKIV. The player supplies their own copies. JKIV contains no Rockstar files and no Vice City Nextgen or VCANGE files.

| Component | What it does here | Licence | Text |
|---|---|---|---|
| JKIV launcher (ours) | The app: PLAY, SETTINGS, HELP, RE-PATCH, save import, the release badge | LGPL-2.1-or-later | `LICENSES/LGPL-2.1.txt` |
| vcfast (ours) | The extra game patches for GTA IV 1.0.8.0 and Vice City Nextgen, including the JKIV Cheat Menu (off by default) | Copyright XxXJoker13XxX; ships in the package only | - |
| Wine 11.17 for the PS4, with the JKIV runtime changes | Runs the games' Windows code (`sce_module/*.prx`, `win/`) | LGPL-2.1-or-later | `LICENSES/LGPL-2.1.txt`, `LICENSES/Runtime-SOURCE.txt` |
| Mesa / RADV | The Vulkan driver for the console's GPU (`libvulkan.prx`) | MIT | `LICENSES/Mesa-MIT.txt` |
| DXVK, the base of Native DXVK | Turns Direct3D 9 into Vulkan | zlib/libpng | `LICENSES/DXVK-zlib.txt` |
| Native DXVK (ours) | Our changes to DXVK for the console | Free to use with credit | `LICENSES/JKIV-Native-DXVK.txt` |
| FusionFix 4.0.5 (ThirteenAG) | Shipped unmodified; laid on at PLAY (SETTINGS > FUSIONFIX > USE MINE keeps the player's) | GPL-3.0 | `LICENSES/FusionFix-GPL-3.0.txt`, `LICENSES/FusionFix-SOURCE.txt` |
| Ultimate ASI Loader (ThirteenAG) | Loads the ASI plugins as `xlive.dll`; laid on at PLAY | MIT | `LICENSES/UltimateASILoader-MIT.txt` |
| XLivelessAddon (ThirteenAG) | Replaces the old online layer GTA IV 1.0.8.0 needs; laid on at PLAY | No licence text published; included by the JKIV owner's decision | - |
| Archive readers (DEFLATE after puff, LZMA, 7z, ZIP, UPS, MD5) | Inside the launcher | LGPL-2.1-or-later; puff structure under the zlib licence | `LICENSES/Decoders-NOTICE.txt` |
| Ubuntu font | Launcher text | Ubuntu Font Licence 1.0 | `LICENSES/UbuntuFont-LICENCE.txt` |

## Thanks

Thanks to [plastikman](https://github.com/plastikman) for orbis-win and his PS4 Wine port, and to [mpereiraesaa](https://github.com/mpereiraesaa) for the original Wine console port. The JKIV Wine runtime is built from them.
