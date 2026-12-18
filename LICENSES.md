# Licences

This page lists what ships inside the JKIV PKG and under which licence, what JKIV does **not** ship and why, and the licence of JKIV's own code. The licence texts are in [LICENSES/](LICENSES/) and also ship inside the PKG (`licenses/`). Credits are in [CREDITS.md](CREDITS.md).

## 1. What ships in the PKG

| Component | File(s) in the PKG | Licence |
|---|---|---|
| JKIV launcher (ours) | `eboot.bin`, `sce_module/relocated_wine_app.prx` | LGPL-2.1-or-later |
| Native DXVK (ours) | `jkiv-files/engines/std-38/d3d9.dll`, `sce_module/dxvknative.prx` | Free to use with credit "Native DXVK by XxXJoker13XxX"; the DXVK base is zlib/libpng |
| vcfast (ours) | `jkiv-files/engines/std-38/vcfast-iv.asi`, `vcfast-vc.asi` | Copyright XxXJoker13XxX; ships in the package only |
| Wine 11.17 for the PS4 with the JKIV runtime changes | `sce_module/*.prx`, `win/` | LGPL-2.1-or-later |
| Mesa / RADV | `sce_module/libvulkan.prx` | MIT |
| FusionFix 4.0.5 | `jkiv-files/fusionfix/` (unmodified) | GPL-3.0 |
| Ultimate ASI Loader (ThirteenAG) | `jkiv-files/engines/std-38/xlive.dll` (unmodified; contains an embedded Bink DLL by RAD Game Tools as distributed upstream) | MIT, see `LICENSES/UltimateASILoader-MIT.txt` |
| XLivelessAddon (ThirteenAG) | `jkiv-files/engines/std-38/XLivelessAddon.asi` + `.ini` (unmodified) | No licence text published; included by the JKIV owner's decision |
| Ubuntu font | inside the title | Ubuntu Font Licence 1.0 |

## 2. What JKIV does not ship

- **Grand Theft Auto IV** and any Rockstar file: you use your own copy.
- **Vice City Nextgen** and **VCANGE**: you apply them to your own GTA IV 1.0.8.0 copy.

## 3. JKIV's own code

LGPL-2.1-or-later, Copyright 2026 XxXJoker13XxX and contributors. See [LICENSE](LICENSE).
