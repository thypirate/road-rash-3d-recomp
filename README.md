# Road Rash 3D Recompiled

![The recompiled port in widescreen: a rider leans into a bend, with rivals ahead](assets/rr3d-bend-with-rivals.jpg)

Static recompilation of **Road Rash 3D** (USA, SLUS-00524) built on
[psxrecomp](https://github.com/mstan/psxrecomp), using the fork
[thypirate/psxrecomp](https://github.com/thypirate/psxrecomp) for this game's fixes.

> [!NOTE]
> Unofficial port. **The game is playable on Windows and on an Apple M1 Mac, but nobody has finished a full playthrough
> yet.** You need your own copy of the game, which is not included. A BIOS dump of your own console is optional. Without
> one, the free OpenBIOS is used.

# Status

- **Disc**: USA (SLUS-00524). The build checks the disc and refuses other versions.
- **Races**: races on levels 1 to 3 reached the finish, an arrest or a wreck, and the results page.
- **Big Game**: the first races, the bike shop, saving and loading were checked. The project owner won several
  races on level 1.
- **Compared with an emulator**: from the start to the first race, the port shows the same screens as Beetle PSX and
  loads the same files in the same order.
- **Testing**: tests used Windows with OpenGL, mostly without a visible window. The project owner played races in most
  test builds and checked the final Windows kit.
- **Not tested yet**: a full playthrough, winning a level, a full memory card, resolutions above 4 times the original,
  slower PCs, the Software and Vulkan renderers.
- **Linux and macOS**: the project owner built and played version 0.2.0 on an Apple M1, and the game plays well there.
  Memory cards and save states work. The game runs at about 50 to 60 fps on that Mac, with some dips. Intel Macs are not
  tested. A Linux kit exists, but nobody has built or played the game on Linux yet.

# Features

All six options are on by default. You can switch each one back to the original on the launcher's Mods page or in the
game menu.

- **Smooth Motion**: races run at up to 60 fps; the original varies, usually from 22 to 28. The race keeps its original
  speed, and the port draws extra pictures between its steps. Riders and wheels move smoothly, too.
- **Widescreen**: races show more of the road, the hills and the sky at the sides. 16:9 is the default, 21:9 is for
  wider screens, and 4:3 is the original view. Menus and movies stay 4:3.
- **Distant Models**: rivals and people on foot keep better models up to about 57 metres, traffic cars at every
  distance. Towns and land keep their roofs, signs and trees as far as the game has loaded them.
- **Steady Geometry**: road lines stay straight and do not jump, textures do not bend, and bikes and riders do not
  flicker. The road far away shimmers less, and tyre smoke is soft instead of blocky. It needs a little more processor
  time.
- **Analog Controls**: the left stick steers gradually, the right trigger accelerates and the left one brakes. A click
  of the left stick zooms back, a click of the right stick looks back. The D-pad and the other buttons work as before.
  With manual gears the triggers change gear, and the right stick accelerates and brakes.
- **Quick Attack**: your rider punches, kicks and swings a weapon 1.5 times as fast, so the next attack can follow
  sooner. Each hit does the same damage, and rivals keep their speed.

Also in this port:

- **Game menu**: F10, or Select and a click of the left stick, opens a menu in the style of the game. It has the
  display, graphics and sound settings and all six options above. Of these six, only the aspect ratio restarts the
  game. You return to the same scene.
- **Save states**: F7, or Select + R1, opens 12 slots with pictures. A save state loads only in the build that made it.
  Memory cards always carry over.
- **Launcher** in the same style. All pictures of the menu and the launcher are drawn by code, there is no game art.
- **Notice of a new version** in the launcher. The launcher tells you when a new version is out. It asks GitHub at most
  once a day and downloads nothing. GitHub sees your internet address, as with every visit. You can turn it off under
  Settings, General.

|            |                                 |
| ---------- | ------------------------------- |
| Players    | 1                               |
| Region     | USA                             |
| Discs      | 1                               |
| Publisher  | Electronic Arts                 |
| Year       | 1998                            |

# How to play

You need:

- **Your own copy of Road Rash 3D** (PlayStation, USA, SLUS-00524), dumped as BIN + CUE.
- **Optional: an SCPH-1001 BIOS** from your own console. Without one, the bundled
  [OpenBIOS](https://github.com/grumpycoders/pcsx-redux) (a free PS1 BIOS) is used.
- Windows 10 or later (64-bit) and about 3 GB of disk space.

Get the newest **build kit** from [Releases](../../releases) (on Windows,
`RoadRash3D-vX.Y.Z-windows-x64-build-kit.zip`). A kit is not the game: it builds the game on your computer from your
own disc. It holds no game code, disc data or Sony BIOS.

1. Extract the kit to a short folder, such as `C:\RoadRash`.
2. Double-click **`RoadRash3D.exe`**. The first start downloads about 200 MB of build tools.
3. Press **Browse Disc** and pick your disc's `.cue` file. A BIOS is optional.
4. Press **Generate & rebuild**. It checks the disc, builds the game and starts it. This took 2 to 3
   minutes on a PC with 16 threads; slower PCs need longer.
5. Double-click `RoadRash3D.exe` to play again.

If you built without a BIOS and add your SCPH-1001 dump later, the next start takes a few minutes once.

A disc that is not the expected dump stops the build. `Build_From_Disc.cmd` does the same build in a console window.
`BUILD_FROM_DISC.txt` has the full Windows, Linux and macOS steps, and `HOW_TO_RUN.txt` lists every option.

# Report a bug

Found a bug? [Open a bug report](https://github.com/thypirate/road-rash-3d-recomp/issues/new?template=bug_report.yml).
Include the kit version, system, settings and the race. A screenshot, short video or save state helps. For a crash or
freeze, attach `psx_last_run_report.json` from the kit or `build-release` folder. It holds folder paths, so replace
your user name first.

# What is planned

A stable and complete port comes first. 60 fps is the limit: there will be no faster mode. The bikes will handle as in
the original, and there will be no new effects, no new models, no AI art, no online play and no two-player mode.

# Build from source

For development. On Windows, in Git Bash, with the retcomm `cmake-clang-v1` toolchain pack.
Players use the build kit instead (`packaging/kit/BUILD_FROM_DISC.txt`).

```bash
git submodule update --init --recursive
source ~/.local/share/retcomm/toolchains/cmake-clang-v1/latest/env.sh
./psxrecomp/tools/ci/build_emitters.sh --build-dir build-win-recompiler
export PSXRECOMP_GAME="$PWD/build-win-recompiler/psxrecomp-game.exe" PSXRECOMP_BIOS="$PWD/build-win-recompiler/psxrecomp-bios.exe"
python psxrecomp/psxrecomp_cli.py generate --config game.toml --project-root . \
  --disc "disc/Road Rash 3D (USA).cue" --bios bios/SCPH1001.BIN
# Configures, builds and puts the mod packages and overlay_toolchain/ beside the program.
python psxrecomp/psxrecomp_cli.py rebuild --config game.toml --project-root . --build-dir build-win --no-pgo
build-win/Road_Rash_3D_Recompiled.exe
```

Put your dumps in `disc/` and `bios/` first (both are gitignored). `generated/`, the game code recompiled from your
disc, stays on your machine and is never committed.

# Folder structure

```text
road-rash-3d-recomp/
├── game.toml, game_options.toml   title config: disc identity, video defaults, options
├── symbols.toml, psx_symbols.h    names of identified game routines and addresses
├── seeds/, codegen_setup.*        recompiler inputs (function entry points)
├── catalog_identity.json, disc_probe.json, .recomp.json   disc identity from the scaffold's probe
├── framework_pins.txt             scaffold snapshot of the framework pins
├── mods/preloaded/                option packages (Smooth Motion, Widescreen, Distant Models, Steady Geometry,
│                                  Analog Controls)
├── assets/                        the app icon and the README picture
├── packaging/                     the build kit: its values, build options and player instructions
├── scripts/                       build kit scripts (they start the shared ones in port-common/kit/) and a start check
├── recomplauncher.json            profile for RecompLauncher
├── src/                           this port's own code (Smooth Motion, Widescreen, Distant Models, Steady Geometry,
│                                  Analog Controls, the rows of the game menu)
├── tests/                         tests that need no disc
├── tools/sync_symbols.py          updates psx_symbols.h from symbols.toml
├── tools/icon/                    the script that draws the app icon
├── psxrecomp/                     the framework (submodule: thypirate/psxrecomp fork)
├── recomp-ui/                     the launcher (submodule: thypirate/recomp-ui fork)
├── port-common/                   code shared by these ports: menu, build kit (submodule: thypirate/psx-port-common)
├── docs/                          how to release and test the port
├── CMakeLists.txt                 build script
├── VERSION                        base version
├── CHANGELOG.md                   what changed in each release
├── LICENSE, LICENSE-PolyForm.md   the licenses
└── CLAUDE.md, AGENTS.md           guidance for people and coding agents
```

# Legal

This port's original code is licensed under the [MIT License](LICENSE). The exceptions are the files that come from
the [PSXRecomp](https://github.com/mstan/psxrecomp) project template, listed in
[LICENSE-PolyForm.md](LICENSE-PolyForm.md): they stay under the PolyForm Noncommercial License 1.0.0, like
[PSXRecomp](psxrecomp/LICENSE) itself. `recomp-ui/` has its own
[MIT license](recomp-ui/LICENSE), and so has [port-common](port-common/LICENSE). The two fonts of the menu are under
the SIL Open Font License 1.1.

Builds include PSXRecomp, so they are for noncommercial use only. PSXRecomp's
[additional permissions](psxrecomp/PERMISSIONS.md) apply to them. Releases must be free to download and play.

Road Rash 3D and its artwork belong to their respective owners, Electronic Arts. This project is not affiliated with
or endorsed by them. No game data is included.

You must own the original game. The game has licensed music. The music is not included. Disc images under `disc/` are
gitignored and must never be committed. Retail BIOS dumps are not redistributed and no C derived from one may be
committed; releases run on the bundled MIT OpenBIOS.

# Credits

- **Road Rash 3D**: published by Electronic Arts. No game data is included in this project (see the disclaimer below).
- **[PSXRecomp](https://github.com/mstan/psxrecomp)** by mstan: the static recompilation framework this port is
  built on. This game's framework fixes live in the [thypirate/psxrecomp](https://github.com/thypirate/psxrecomp)
  fork.
- **[recomp-ui](https://github.com/RetroPortingToolKit/recomp-ui)**: the launcher, used through the
  [thypirate/recomp-ui](https://github.com/thypirate/recomp-ui) fork.
- **Courier Prime** by the Courier Prime Project Authors and **Yanone Kaffeesatz** by the Yanone Kaffeesatz Project
  Authors: the fonts of the menu and the launcher.
- **[OpenBIOS](https://github.com/grumpycoders/pcsx-redux)** from the PCSX-Redux project: the free PS1 BIOS
  bundled with releases.
- **[Beetle PSX](https://github.com/libretro/beetle-psx-libretro)** (Mednafen): the reference emulator the
  recompiled game is tested against.
- **[chtdb](https://github.com/duckstation/chtdb)**, the DuckStation cheat list, and the authors of its Road Rash 3D
  cheats: leads to the money, health and bike condition in memory. No text was copied.
- **[SDL3](https://github.com/libsdl-org/SDL)**, libchdr, zlib, libwebp, toml11, stb_image, xxHash, json11,
  TinyCC, the Python embeddable package (overlay toolchain) and the other libraries listed in
  [psxrecomp/THIRD_PARTY_ATTRIBUTION.md](psxrecomp/THIRD_PARTY_ATTRIBUTION.md).
- Three public projects about the later game *Road Rash: Jailbreak*. Their notes and code are leads for our analysis.
  No code was copied:
  - **[road-rash-jailbreak](https://github.com/dubrovskiy-yevhen-stakelogic/road-rash-jailbreak)** by
    dubrovskiy-yevhen-stakelogic (MIT): notes on formats, roads and streaming.
  - **[roadrash-jailbreak-decomp](https://github.com/toxicUnicorn/roadrash-jailbreak-decomp)** by toxicUnicorn
    (MIT): names and structure of the game's functions.
  - **[jailbreak-recomp](https://github.com/Hotwire114/jailbreak-recomp)** by Hotwire114 (LGPL-2.1 or later): a
    port built on PSXRecomp.

# Disclaimer

The owner directs this project and uses AI for most of the code and analysis. The owner tests builds before a
release. This project has no connection to the makers or owners of the game.
