# JKIV 1.00 (PS4): source of release r12

This repository is the source of the **JKIV 1.00 r12** PS4 package, taken from the exact commits that built it.
The only changes against those commits: local machine paths in `jkiv/title/make_pkg.sh`, `jkiv/title/make_title_patch.sh`
and `runtime/jkiv-wine/a2_build.py` are replaced by environment variables (no effect on the package), plus `LICENSE`,
`LICENSES/`, `.github/FUNDING.yml`, `.gitattributes` and this README.
JKIV is a PS4 (GoldHEN) launcher that runs your own PC copy of GTA IV and Vice City Nextgen. It contains no game files.

## Release r12

| | |
|---|---|
| Package | `IV0000-JKIV00001_00-JKIV000000000001.pkg` (shipped as `JKIV-1.00-r12.pkg`) |
| sha256 | `b5be477cffaa06f74cbb600356e8f7065bd1f864b4364f30db11946bae45c235` |
| Size | 885260288 bytes |
| Built | 2026-12-11 15:53 (+0100) |
| Content | `MANIFEST-r12.tsv`: every file in the package (path, size, sha256), from the build's own file list |

## Where each part comes from

| Folder | What | Source commit (original working repo) |
|---|---|---|
| `jkiv/launcher`, `jkiv/title`, `jkiv/engines`, `docs/launcher` | Launcher (UI, PLAY, settings, RE-PATCH, save import), title + PKG build scripts, engine.ini | `3b977a7` (launcher branch). The title was built from `8efd3a1`; `3b977a7` only changes the order of the build checks in `make_pkg.sh`, not the package content. |
| `runtime/jkiv-wine` | Wine runtime patches and host tests: jkiv-wine-3 v2 (decommit keep, file switch `pw_decommit_keep`; A2 fast waits present but OFF in r12) | `f32130c` (runtime branch) |
| `engine/`, `tools/jkiv_rt/` | Prod build scripts for the D3D9 client and the native server (Blur/NFS/dev code compiled out) | `de8bcd5` (main branch) |

## Binaries in r12 that are not built from this repo

These are inputs to the package and are listed here by sha256 (first 8 characters; full values in `MANIFEST-r12.tsv`).

| File in package | sha256 | Notes |
|---|---|---|
| `jkiv-files/engines/std-38/d3d9.dll` | 0271c3ce | Prod D3D9 client (built with `engine/jkiv_prod_client.py`) |
| `sce_module/dxvknative.prx` | 040b55db | Prod native server (built with `engine/jkiv_prod_server.py`) |
| `jkiv-files/engines/std-38/vcfast-vc.asi` / `vcfast-iv.asi` | f2f7da82 / 63e1d502 | Game patch plugin, per game |
| `jkiv-files/fusionfix/*/plugins/GTAIV.EFLC.FusionFix.asi` | 937c9df9 | FusionFix 4.0.5 (third party) |
| `sce_module/libvulkan.prx` | edfd22a5 | RADV with vk-lift (mask 0x4cd in engine.ini) |
| `sce_module/ntdll.prx` | 93ab4957 | jkiv-wine-3 v2 ntdll after the build's name neutralisation (input before neutralisation: 015d7de9) |
| `sce_module/wineserver.prx` | f697ed3a | jkiv-wine-3 v2 wineserver after neutralisation (input before neutralisation: 44798018) |

The Sony SDK tools used to make the package (PkgTool) and the Wine/Mesa/DXVK source trees are not in this repository.
Licences shipped in the package are in `jkiv/title/licenses/`.

## Key r12 settings (`jkiv/engines/std-38/engine.ini.in`)

- Up to 60 FPS default, 30 FPS lock option
- `fastwait = 0` (A2 fast waits off: lost-wake hang found in review)
- `decommit_keep = 128` (both games)
- vk-lift `0x4cd`; RADV arena 256/1792; RADV shader cache in `/data/JKIV/System/cache/radv`
- VC-only knobs (shadows, grass, trees) only in `[tier.vc]`

## Player guide

See `docs/launcher/JKIV-README-player.md` (also shipped in the package as `docs/README.md`).

## Licence

See `LICENSE` (LGPL-2.1 for our code; Native DXVK terms in `LICENSES/JKIV-Native-DXVK.txt`).

## Support

If you like the work: [Ko-fi](https://ko-fi.com/jokerx13)
