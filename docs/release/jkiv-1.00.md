# JKIV 1.00: Official Build

| Item | Value |
|---|---|
| Package | `JKIV-1.00.pkg` (IV0000-JKIV00001_00-JKIV000000000001), 885,653,504 bytes |
| PKG sha256 | `c19b2528a37939df983af66239b978292bd7e510001f5651283bb5f4b27955c6` |
| Built from | launcher commit `64c748d` (internal build id `JKIV 1.00 r13`) |
| `jkiv-files/release.txt` | `814e2b45f4d5bce16c69845312ccbeb30f91f50eaadf5387c552e2ab5bc43342` (1709 files) |
| `jkiv-files/release.sig` | Ed25519, 64 bytes, key ID `AC6DB37B` (public key in `jkiv/launcher/src/jk_release_key.h`) |

How it was signed:
- The owner signed `release.txt` himself, with the offline release key and his own passphrase.
- The build verified the signature against the public key ("Signature Verified Successfully"), and the launcher's own check on the package mirror gave `official files=1709 changed=0`.

What it is: the content of 1.00 r12 (see `jkiv-1.00-r12.md`), unchanged, plus the Official Build signature.
Against r12, exactly four package files differ: `sce_module/relocated_wine_app.prx` (the launcher: signature check, badge, About), `docs/README.md`, and the two new files `jkiv-files/release.txt` and `jkiv-files/release.sig`.
Client `0271c3ce`, native server `040b55db`, vcfast, Wine runtime, Vulkan driver, FusionFix and the shader caches are byte-identical to r12.

The launcher shows only "JKIV 1.00"; the build id is written to the log and the support bundle.
