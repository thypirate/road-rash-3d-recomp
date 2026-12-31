# Road Rash 3D Recompiled

Static recompilation of **Road Rash 3D** (USA, SLUS-00524) built on
[psxrecomp](https://github.com/mstan/psxrecomp), using the fork
[thypirate/psxrecomp](https://github.com/thypirate/psxrecomp) for this game's fixes.

> [!NOTE]
> Unofficial port. **This project is in development and is not ready to play.** You need your own copy of the game,
> which is not included.

|            |                                 |
| ---------- | ------------------------------- |
| Players    | 1                               |
| Region     | USA                             |
| Discs      | 1                               |
| Publisher  | Electronic Arts                 |
| Year       | 1998                            |

# Status

- **The first Windows build works.** With an SCPH-1001 BIOS, with OpenBIOS and with the fast boot, the game reaches the
  menu and starts a race.
- **Whole races run** from the start to the results page. The screens and the order in which files load, up to the race
  start, are the same as in the Beetle PSX emulator.
- **Smooth Motion**: races at 60 pictures a second. The original varies, usually from 22 to 28. The race itself still
  steps 30 times a second, and a picture halfway between two steps is drawn. The movements of
  riders and the turning wheels are smooth, too. It is on by default; `Original` on the Mods page switches it off.
- **Widescreen**: races show more of the road, the hills and the sky at the sides. `16:9` is the default, `21:9` is for
  wider screens, and `4:3` brings back the original width. Menus and movies stay 4:3. A savestate made in the pause
  menu shows 4:3 until the race goes on.
- **Distant Models**: rivals and people on foot keep better models up to about 57 metres, traffic cars at every
  distance. Towns and land along the road keep their roofs, signs and trees as far as you can see. The original changes
  rivals and people to very simple models after 16 to 24 metres, far cars to a flat picture, and lets the details of a
  street pop in at 157 metres. It is on by default; `Original` on the Mods page brings that back.
- **Steady Geometry**: road lines stay straight and do not jump, textures do not bend, and the road far away shimmers
  less. The parts of bikes and riders keep their order, so they do not flicker. The original rounds every point to a
  whole pixel and sorts the parts of a bike anew in every picture. It is on by default; `Original` on the Mods page
  brings that back.
- **Analog Controls**: with a gamepad, the left stick steers gradually, the right trigger accelerates and the left one
  brakes. The D-pad, Cross and Square work exactly as before. A click of the left stick zooms back, a click of the right
  stick looks back (they do what L2 and R2 do). With manual gears the triggers still change gear, and the right stick
  accelerates and brakes. `Original` on the Mods page brings back the digital pad.
- **Game menu**: F10, or Select and a click of the left stick, opens a menu in the style of the game. It has the
  display, graphics and sound settings and all options above. Only the aspect ratio restarts the game. F7, or Select
  and R1, opens the save states. The launcher has the same look. All pictures are drawn by code, there is no game art.
  With the analog controls, the view changes when Select is let go, so that these button pairs do not change it.
- Most of this comes from automatic test runs without a visible window. The owner has also played part of one race,
  which stayed at 60 pictures a second. The first Big Game races, saving and loading work in those runs. **Not tested
  yet**: a whole game played by a person, winning a level, the sound by ear, Linux and macOS.
- **No release yet.** The build kit for players works on Windows. The Linux and macOS kits are packed, but nobody has
  built or played them.

# What is planned

The project is days old. The plan is to build a stable and complete port first. After that come other
options. Each option will have a switch back to the original look. 60 fps is the limit: there will be no faster mode.
The bikes will handle as in the original, and there will be no new effects, no new models, no AI art, no online play
and no two-player mode.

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
├── assets/                        the app icon
├── packaging/                     the build kit: its values, build options and player instructions
├── scripts/                       build kit scripts (they start the shared ones in port-common/kit/) and a start check
├── recomplauncher.json            profile for RecompLauncher
├── src/                           this port's own code (Smooth Motion, Widescreen, Distant Models, Steady Geometry,
│                                  Analog Controls, the rows of the game menu)
├── tests/                         tests that need no disc
├── tools/sync_symbols.py          updates psx_symbols.h from symbols.toml
├── psxrecomp/                     the framework (submodule: thypirate/psxrecomp fork)
├── recomp-ui/                     the launcher (submodule: thypirate/recomp-ui fork)
├── port-common/                   code shared by these ports: menu, build kit (submodule: thypirate/psx-port-common)
├── CMakeLists.txt                 build script
├── VERSION                        base version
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
