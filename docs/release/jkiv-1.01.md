# JKIV 1.01: Official Build

| Item | Value |
|---|---|
| Package | `JKIV-1.01.pkg` (IV0000-JKIV00001_00-JKIV000000000001), 888,995,840 bytes |
| PKG sha256 | `3d99dc5a8c3ae811ba6af3e725b04cf25a5f3fe6dfd7e861d38ed82a8cd93265` |
| Built from | launcher commit `00d18ee` (internal build id `JKIV 1.01 r22`) |
| `jkiv-files/release.txt` | `be8aec49a979a7ab3cecfebb04f4936e54f14e497cf7b0a71ce2272dac6aec87` (1712 files) |
| `jkiv-files/release.sig` | Ed25519, 64 bytes, key ID `AC6DB37B` (public key in `jkiv/launcher/src/jk_release_key.h`) |

## GTA IV: the freeze while saving (issue #5)

- **Cause**: GTA IV 1.0.8.0 keeps the listening time of 20 radio stations, and the number of entries a save writes lies right behind that list. Copies with the three extra stations from the episodes have more stations than the list has room for: one index is let through, its seconds land on that number, and the next save gets a wrong size and never ends. The error is in the running game, not in the savegame. It is a known bug of the PC game with those stations.
- **Fix**: `vcfast-iv.asi` keeps the listening time inside its list. ZolikaPatch has the same kind of fix, and Vice City Nextgen already loads it.
- **Tested on a PS4** with the test build of the same source: with an extra station forced on, the game froze at the first save without the fix and finished 6 of 6 saves with it. A player's save from before Concrete Jungle was played to the end of the mission: the autosave and a save after it went through. The package's own `vcfast-iv.asi` was started and loaded the save made after the mission.
- Vice City Nextgen: an ordinary save and autosaves were tested again; its files are unchanged.

Against 1.00 (r21) exactly three signed files differ: the launcher (`relocated_wine_app.prx`: the version shown), `engine.ini` (checksum and a comment) and `vcfast-iv.asi` (7f5daee1); plus `docs/README.md` and the release files.
The console's own information screen still says 01.00, so the package installs over the older ones as before.
The history of 1.00 is in `jkiv-1.00.md`.
