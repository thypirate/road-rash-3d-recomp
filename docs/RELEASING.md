# Releasing

Follow the [shared guide](https://github.com/thypirate/psx-port-common/blob/main/docs/RELEASING.md) with these changes.

## This port's values

The names the guide writes as `<PRODUCT>`, `<ENV_PREFIX>` and so on are in `packaging/port.env`.

| | |
|---|---|
| Disc | one: Road Rash 3D (USA), SLUS-00524 |
| Setup launcher | `RoadRash3D.exe`, built with `-DRR3D_SETUP_HOST=ON` |
| Game | `Road_Rash_3D_Recompiled.exe` |
| Developer build folder | `build-win` |

The two workflows in `.github/workflows/` must name the commit that `port-common/` is pinned to. Change them in the same
commit that moves `port-common/`.

## No playtest zip

This port has no `scripts/release_zip.sh`, no `scripts/test_build.sh` and no `.githooks/`: skip those parts of the
guide. Check the working build first instead (it needs the disc and a BIOS, so it runs on the developer's machine only):

```bash
python scripts/smoke_boot.py                 # starts build-win hidden and muted, checks that the game starts
python -I port-common/tools/audit_exe.py build-win/Road_Rash_3D_Recompiled.exe \
  --disc "disc/Road Rash 3D (USA).bin" --against bios/SCPH1001.BIN
```

`audit_exe.py` compares every 32-byte run of the exe with the disc's data track and the BIOS. The exe is compiled from
translated code, so a match means that disc or BIOS bytes were copied into it: do not release that build.
It needs numpy.

## Kit test

Build the kit both ways: with `RoadRash3D.exe`, and in another fresh folder with `Build_From_Disc.cmd`, the disc and the
BIOS named. Each build must reach the menu, start a race, save and load a memory card, and load a save state it made
itself. The owner tests the kit and OKs it before anything is published.

## Translation pack

Run the release workflow with `translate_pack` on. It builds the pack but never publishes it. The shared guide has the
commands to download it and to check it against the disc. Then test that same zip in a fresh folder: translate through
the setup window, reach the menu, start a race, save and load a memory card, and start it a second time. Attach the
tested zip and its `.sha256` file to the release by hand, and add it to the list of downloads in the release notes.
