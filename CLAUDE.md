# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this repo is

An investigation and static-recompilation project for **Road Rash 3D (USA), SLUS-00524** (one disc, 1998,
PlayStation, publisher Electronic Arts, one player), built on the [PSXRecomp](https://github.com/mstan/psxrecomp)
framework (PolyForm Noncommercial 1.0.0). Two goals, in order:

1. **Understand** how the shipped game works from the original bytes. Findings go to `scratchpad.md` with addresses
   and evidence.
2. **Reproduce and test**: recompile it with PSXRecomp, check the native build against a reference emulator, then add
   modern features that keep the game's feel.

The repo is `thypirate/road-rash-3d-recomp`, public since 1 January 2027. The newest release is the one in `VERSION`, as
build kits and, since 0.3.0, a translation pack for Windows. Both work on Windows. Build choices: `MAX_PLAYERS 1` and
the PGXP build flavor are on from the start, because both are part of the savestate format. PGXP does nothing until Steady Geometry switches it on.

The layout is PSXRecomp's New Project Layout: game code and config at the root, `psxrecomp/` as a submodule on the
fork `thypirate/psxrecomp`, branch `main`, and `recomp-ui/` (the launcher) on the fork `thypirate/recomp-ui`, branch
`master`. `port-common/` holds code shared by these ports (`thypirate/psx-port-common`, MIT, **public**, branch
`main`). This port uses the menu and the build kit pipeline from it.

**The generator's first local commit must never be pushed: it holds a local path.** `main` starts as a new first
commit.

## Status

On 1 January 2027:

- The first Windows build works. With an SCPH-1001 BIOS, with OpenBIOS and with the fast boot, the game reaches the
  menu and starts a race. OpenBIOS needs the framework fix for `strtol` (psxrecomp PR #70): the camera file has
  letters directly behind its numbers.
- Player builds and `build-win` use the framework's faster code paths (`RR3D_FAST_CODE`, see "Windows build").
- Whole races run to the results page: finish, arrest and wreck. Compared with Beetle PSX from boot to the race start:
  same screens, same files in the same order.
- No code of the game's EXE runs interpreted, checked in a chain of race, results, movie, second race and results.
- Smooth Motion is built and on by default. The owner's test ride (course 1, visible window, 4x) stayed at 60.
- Widescreen is built: 16:9 (default) and 21:9. Tested in hidden runs on levels 1 to 3, and the owner rode course 1
  at 16:9 and at 21:9.
- Distant Models is built and on by default. Tested in hidden runs on levels 1 to 3, and the owner rode course 1 with it
  at 60, with its towns and land along the road too.
- Steady Geometry is built and on by default. Tested in hidden runs on levels 1 to 3, and the owner rode two races with
  it, and course 1 with its steady order of bikes and riders at 60.
- Analog Controls are built and on by default. Tested in hidden runs with a virtual gamepad. With a real one,
  the owner made one ride of about a minute (Xbox One controller).
- The game menu, the save states screen and the launcher have the look of the game. Tested in hidden runs.
- The first Big Game races, saving and loading were tested in hidden runs with the retail BIOS and OpenBIOS.
  The owner won several races on level 1 and saved there (1 January 2027). Nobody has won a level yet.
- The Windows kit for 0.1.0 passed its hidden checks (both ways to build, menus, memory card, save states), and the
  owner approved it after a short check. Version 0.1.0 is published (1 January 2027).
- Mac: the owner built and played 0.2.0 on an Apple M1 and reports that it plays well (2 January 2027). Memory cards
  and save states work. The frame rate is close to 50 to 60 with some dips; resolution and aspect ratio were not noted.
- Not tested: a whole game played by a person, winning a level, a full memory card, sound by ear, Intel Macs and Linux.
  The Linux kit is packed but was never built or played.

## Smooth Motion

`src/rr3d_smooth.c` (plugin), `src/rr3d_riders.c` (riders), `src/rr3d_blend.h` (calculations), option package
`rr3d.enhancement.smooth-motion`: `smooth` (default) or `original`. The option can change during a race.

- One turn of the race loop (from 0x8001F634) reads the pads, ticks the clock, draws the picture that the turn before
  prepared, steps the race (0x8001F140), prepares the next picture (from 0x80022464) and waits for the swap.
- The plugin lets each turn take one refresh and steps the race in every second turn, by two refreshes. The picture
  between two steps shows everything halfway. The halfway values stay in RAM until the HUD call (0x8001C0CC), before
  any race code runs.
- Race steps of one refresh also give 60 pictures a second, but the bikes then crashed more often: 4 of 8 rides
  against 0 of 8.
- It needs `[timing] guest_cycle_scale` and a faster GPU, only while a race runs. The savestate holds the CPU gate,
  but not the GPU scale, so the plugin sets both after a load.
- The race and the smoke use the same random numbers. The turn between two steps must not take one.
- Riders: the game blends two poses of a clip only for the finest model, follows the lean in whole poses and starts a
  new clip at once. The plugin blends every model, lets the lean follow softly and fades a jump out in 0.16 seconds.
- The race must not see the smooth poses. The game works out its own pose first (0x80091928, called twice), and that is
  put back after the drawing. For people on foot the game makes the collision box from the body and its offset before
  that, so these two are never changed. A ride with steering keys on level 3 fails without this rule; one without keys
  does not show it.
- A wheel turns by half its step in each of the two pictures.
- A change of `mod_function_entry_funcs` in `game.toml` needs `generate` and a rebuild. `RR3D_60FPS=0` or `1`
  overrides the option for test runs. The debug command `mod_cmd` with the name `rr3d_smooth` shows the counters.
- Bikes have animation records too. Their part mask has all bits set, but a bike has only 5 parts, and the part list of its
  rider follows right behind. Never read or write more parts than the finest version of the object has (`parts_of`): old
  pointers in the rider's list stop the game.
- Test without the disc, in the project folder:

```bash
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_smooth_test.c src/rr3d_smooth.c -o build-win/rr3d_smooth_test.exe
build-win/rr3d_smooth_test.exe
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_riders_test.c src/rr3d_riders.c -o build-win/rr3d_riders_test.exe
build-win/rr3d_riders_test.exe
```

## Widescreen

`src/rr3d_widescreen.c` (plugin), option package `rr3d.enhancement.widescreen`: `16_9` (default), `21_9` or `4_3`. The
framework draws the wider picture; the plugin widens the game's own side tests.

- **When it is wide:** from the first sky of a race picture (0x80021E08) until the game clears the screen for another
  one (0x8003B7A0). Pause and the still picture after the finish stay wide. A savestate load or a reset starts at 4:3,
  so a savestate made in the pause menu shows 4:3 until the race goes on. Finish, arrest, wreck and quit all go through
  0x800496F8, which clears the screen before the results page and any movie.
- The margin is a sixth of the shown width at 16:9: 61 in races. At 21:9 it is 137.
- **Road:** two tests drop whole pieces (0x80030980, 0x80030B44). The hand-written routine 0x800100E4 marks each corner
  as left or right of the 4:3 picture; without the hook at 0x80024EFC, faces at the edges are missing.
- **Near limit:** the game leaves out a face when all its corners are nearer than 60. In a wider view a wall close to
  the bike then ends inside the added strip. The plugin lowers the limit with the width: 45 at 16:9, 35 at 21:9.
- **Sky, clouds and painted hills** end at the 4:3 width in the original. The plugin widens or repeats them.
- The hills are MDEC-compressed. The framework takes a picture with MDEC data for a movie and shows it at 4:3, so the
  plugin calls `psx_mod_set_world_scene_uses_mdec(1)`. It needs psxrecomp PR #71 or later.
- To load the hills again, the plugin writes -1 ("none") as the hills in video memory. The game uses that number as an
  index right after the hook (0x8002037C), so no other negative number is safe.
- A gap beside a near hill on course 2 is in the original too, also at 4:3.
- A change of the hook or cull lists in `game.toml` needs `generate` and a rebuild. `RR3D_WIDESCREEN=21:9`, `16:9` or
  `4:3` overrides the option for test runs. The debug command `mod_cmd` with the name `rr3d_widescreen` shows the state.
- Test without the disc, in the project folder:

```bash
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_widescreen_test.c src/rr3d_widescreen.c -o build-win/rr3d_widescreen_test.exe
build-win/rr3d_widescreen_test.exe
```

## Distant Models

`src/rr3d_models.c` (plugin), option package `rr3d.enhancement.distant-models`: `detailed` (default) or `original`. The
option can change during a race. It uses only the models of the game.

- Bikes and riders have four versions of their model, people on foot three. All are always in memory. The game picks
  one by distance (0x80023EB0 before drawing, 0x80024A80 after) from the tables at 0x800B5124, 0x800B5144,
  0x800B5164 and, for traffic cars, 0x800B510C. The plugin writes other limits into them at the start of each race
  picture (0x80021E08).
- The finest version has coordinates that are 16 times finer. Beyond about 2,000 units they overflow: riders stand in
  the sky and the game stops. So it is used up to 1,536 units (25 m), then a version with plain coordinates.
- Beyond 3,500 units (57 m) the coarsest version comes back, as in the game. At a race start with all rivals in view
  the option costs about 12 % more processor time; without this limit it was about 21 %.
- Traffic cars keep their finest version (39 faces) at every distance; the coarsest is a flat picture of 2 faces. So
  that the fine coordinates do not overflow, a car beyond 1,536 units is drawn with a matrix and a position that are
  16 times smaller (hooks 0x80024910 and 0x800318F0). The third number of their table, 5,760, must stay: the game also
  calculates the size of a far car from it (0x80024898).
- The road and the land beside it come in pieces, up to 12 in view (list 0x80111460, 32 places of 128 bytes at
  0x800D84D0). Each part of a piece has a coarse and a detailed version. The coarse one lacks roofs, signs and the
  colours of trees. The game (0x80030E5C) takes the detailed one below 9,600 units (157 m), for three pieces at most.
  The plugin lifts both limits (hooks 0x80030F40, 0x80030F48 and 0x8002ED3C).
- A detailed piece needs up to three textures, and video memory has five places for them. The plugin gives them to the
  nearest pieces first (0x8002ECDC). A piece without a place stays coarse. New pieces still appear when the game loads
  them, 250 m to 900 m ahead in our rides.
- One picture must fit into the 103,948 bytes of drawing memory, or the game draws it in two parts in the wrong order.
  Above 100,000 bytes the farthest detailed piece of the road becomes coarse, then the next one. With three pieces left
  the plugin goes back to the limits of the game until a picture needs less than 65,000. The pieces come back one by one
  below 85,000.
- A savestate holds the tables, so both choices write their limits. `RR3D_MODELS=0` or `1` overrides the option for test
  runs. The debug command `mod_cmd` with the name `rr3d_models` shows the most bytes and the number of steps back.
- Test without the disc, in the project folder:

```bash
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_models_test.c src/rr3d_models.c -o build-win/rr3d_models_test.exe
build-win/rr3d_models_test.exe
```

## Steady Geometry

`src/rr3d_geometry.c` (plugin), option package `rr3d.enhancement.geometry`: `steady` (default) or `original`. The option
can change during a race.

- The console rounds each projected corner to a whole pixel and maps textures without depth. That bends and shakes road
  lines, the edge of the road and its grain. The framework's PGXP draws with the exact places and depths instead.
- PGXP can follow every load and store. That made the main thread 60 to 70 % slower in a race. So in a race the
  plugin switches this off (`pgxp_set_manual_transport`), and its table `SITES` names the 99 places where the game copies
  corners: from the GTE into a table, from a table into a drawing packet, and for the area test.
  11 more hooks sit on the area tests (NCLIP): only there may the exact corner go into the GTE register, because
  moving a value into it makes PGXP forget the exact place. This costs 2 to 12 %, and the hooks cost `original` about
  3 %. Menus use the full tracking.
- The area test must use the exact places too. Otherwise thin and far faces get lost.
- `texture_lod` and `anisotropic_filtering` in `game.toml` are against shimmer. They only work on corners with a known
  depth, so they do nothing with `original`.
- The plugin changes no memory and no registers of the game, except the result of the area test.
- `RR3D_GEOMETRY=0` or `1` overrides the option for test runs. `RR3D_GEOMETRY_ALL=1` uses the full tracking in races
  too: compare with it after a change of the table. The debug command `mod_cmd` with the name `rr3d_geometry` shows
  the state and takes `on`, `off`, `all` and `hand`; `geom_correction` counts faces with and without exact corners.
- `src/rr3d_sort.c` belongs to the same option. The game sorts faces into depth steps, near the camera 8 units deep. The
  borders of the steps stand still in the world, so a moving bike changed the order of its faces in most pictures: 5 to
  20 faces each time. Now the steps move with the bike (its GTE depth), a rider uses the middle of the own bike, and a
  face keeps its step until it has left it by half a step. One hook before the shift at `0x80031A2C` changes `v1`, which
  the game loads anew right after. Only bikes and riders are changed, no cars and no people on foot.
- `src/rr3d_smoke.c` belongs to the same option. A puff of smoke (`0x800332B0`) is a tiny picture, enlarged into blocks. The
  hooks mark the packets that the routine adds to the list (`psx_mod_tag_soft_primitive`), and the framework draws those
  few with bilinear filtering, whatever the texture filter setting is. Everything else stays sharp, and the game's memory
  stays as it is. OpenGL is tested in the game. Vulkan has the same code, but nobody has looked at it there.
- Test without the disc, in the project folder:

```bash
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_geometry_test.c src/rr3d_geometry.c -o build-win/rr3d_geometry_test.exe
build-win/rr3d_geometry_test.exe
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_sort_test.c src/rr3d_sort.c -o build-win/rr3d_sort_test.exe
build-win/rr3d_sort_test.exe
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_smoke_test.c src/rr3d_smoke.c -o build-win/rr3d_smoke_test.exe
build-win/rr3d_smoke_test.exe
```

## Analog Controls

`src/rr3d_controls.c` (plugin), option package `rr3d.enhancement.controls`: `modern` (default) or `original`. The option
can change during a race.

- The game has analog code for a DualShock: left stick X steers, right stick Y is throttle and brake, both through the
  curve at 0x80056108. But with such a pad it ignores the D-pad, Cross and Square. So the port keeps the digital pad and
  answers "analog" only for the part that a stick or trigger controls: hooks 0x8004EFE8 (steering) and 0x8005168C
  (throttle and brake). The curve gets the stick from the plugin.
- The pad routine works out the commands of a digital pad and stores them at 0x800A095C. The bits of an analog part keep
  their old value there, as with an analog pad.
- The last one used stays in charge: the D-pad or a lean button takes steering back, Cross or Square the pedals.
- Nitro stays as on a digital pad: two quick full pulls of the throttle with D-pad down. The game asks for the pad type
  there too (0x8004FBC8), but an analog pad needs only one press, and a kick (D-pad down and Circle) would waste nitro.
- In a race the triggers are no longer L2 and R2; clicks of the left and right stick are. The layout with manual gears
  keeps them. Menus and the pause menu get the pad unchanged.
- Select changes the view as soon as it goes down, but Select with L3, R1, L1 or R3 is a shortcut of the framework
  (menu, save states, fast forward, rewind). So in a race the game gets Select when it is let go, for six pad reads, and not at
  all after a shortcut. The menu opens before the pad is read in that picture, so the plugin may never see L3: more than
  150 ms between two pad reads count as an open menu. `original` leaves Select alone.
- `game.toml` locks the pad type to digital (`lock_mode`). Without it, choosing a gamepad in the launcher saves the type
  "Analog". The plugin may only present a digital pad, so the framework then sent no buttons at all in a race: Cross,
  Square and the D-pad were dead, and only the triggers and sticks worked.
- Tests must use the virtual gamepad (`set_input` with `"layer":"host"`). A plain override skips the plugin. Test with
  the `settings.toml` that the launcher writes as well: `--no-launcher` in a fresh folder does not show such faults.

```bash
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_controls_test.c src/rr3d_controls.c -o build-win/rr3d_controls_test.exe
build-win/rr3d_controls_test.exe
```

## Quick Attack

`src/rr3d_attack.c` (plugin), option package `rr3d.enhancement.quick-attack`, option `attack_speed`: `quick` (default) or
`original`. The option can change during a race.

- An attack is an animation with a number from 50 to 87 (rider + 524). It starts when the button is let go. A long press
  plays a wind-up first.
- The game decides who is hit, and the damage, when the swing starts. The animation only keeps the rider busy. So the
  option changes no hit, but the next attack can start sooner: 6 punches instead of 3 in 130 pictures at 60 fps.
- The record of an animation (0x800D9658, 2,392 bytes each) holds the ticks for each pose at + 24. The game sets them
  when a clip starts. Before the animations move on (0x80091B98, a hook shared with Smooth Motion), the plugin sets two
  thirds of that number for the player's rider. It leaves every other number alone.
- Measured at 60 fps: punch 42 to 28 pictures, kick 32 to 22.

```bash
clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
  tests/rr3d_attack_test.c src/rr3d_attack.c -o build-win/rr3d_attack_test.exe
build-win/rr3d_attack_test.exe
```

## Game menu, save states and launcher

`src/rr3d_game_menu.c` registers the look `road_rash` from `port-common/menu/` (`look_road_rash*.cpp`, fonts
Courier Prime and Yanone Kaffeesatz).

- The rows of the pages Game and Controls and "Steady geometry" on the page Graphics are in `rr3d_game_menu.c`. Their
  package, feature, option and value ids must match `mods/preloaded/packages/`. All other rows come from
  `port-common/menu/menu_look.cpp`.
- "Steady geometry" names the key `graphics.pgxp`. So it takes the place of the common row "PGXP precision".
- Of this port's own options, only the aspect ratio needs a restart of the game. The others change during a race. The
  common rows for the renderer, the render thread and the CRT filter restart the game too.
- The owner approved the design on 31 December 2026. Everything is drawn from plain shapes, with no game art.
- A change of the look goes into `thypirate/psx-port-common`, on its own branch. Push that repo before this one. It is
  public, so ask the owner before a push that names this game.
- `port-common/tests/menu_preview.sh` draws every screen as a picture, without the game.
- The launcher's brand mark, controller and memory card pictures are original art since recomp-ui 65d1b18. Never go
  back to an older pin: those pictures show Sony marks.
- A `RR3D_...` variable of a test run overrides the option, so the row in the menu then changes nothing.

## Disc facts

- One data track (MODE2/2352), 259,618 sectors, 610,621,536 bytes. No CD audio. `SYSTEM.CNF`, `SLUS_005.24` and the
  folder `DATA` with 488 files. The checksums are in `game.toml`.
- Boot EXE `SLUS_005.24`: load address 0x80010000, text size 0xB2000, entry 0x800A5950.
- Three levels (`LEVEL1` to `LEVEL3`) and 46 races (`RACE_n.STP`). The road comes from `STREAM.STR` in pieces of
  0x4000 bytes while the race runs.
- The race clock counts 300 a second, 5 for each refresh. A race has no fixed picture rate: a turn takes as long as
  its work needs, mostly 2 or 3 refreshes. Menus and the pause screen run at 60.
- Mode byte 0x8010F640: 1 = a race runs. Race clock 0x8010F648. Bikes 0x800C5F28, 0x4AC bytes each, the player first.
  Camera 0x800D7F40. Missing road pieces 0x800C227C: must stay at 0 or 1 in test races.
- When road data comes too late, the game opens its pause screen with "CD Read Error" and goes on after Cross.
- Time Trials can take two players, but they take turns on pad 1. Pad 2 does nothing.
- The engine is related to the later *Road Rash: Jailbreak*: the race clock and many file formats are the same, the
  race loop and the code layout are not. **No address from Jailbreak applies here.**

## Overlays

None. All game code is in `SLUS_005.24`, nothing unpacks code, and the game does not change its own code. The code in
RAM was the same as on the disc at every one of 44 stops: movies, menus, bike shop, races and results. So there is no
`aot/` list.

The scaffold missed two entry points: a timer handler set through a pointer (0x8009E784) and a clear loop that jumps
into its own row of stores (0x80010090 and the addresses after it). They are in `seeds/ghidra_funcs.txt`. If a run
report shows interpreted game code, look for one more missed entry point first.

## Windows build (primary)

Native build with the retcomm `cmake-clang-v1` pack (llvm-mingw clang, UCRT; ships cmake, ninja, zlib, SDL3 and
Python). Work in Git Bash and source the pack's `env.sh` first in every shell: Git Bash puts its own `/mingw64/bin`
ahead of the toolchain, and a foreign `libstdc++`/`libc++` DLL makes tools exit non-zero with no output
(`psxrecomp/docs/WINDOWS_TOOLCHAIN_TRAPS.md`). Use the pack's `python` (or `py -3`); a bare `python` or `python3`
outside it is the Microsoft Store stub.

```bash
source ~/.local/share/retcomm/toolchains/cmake-clang-v1/latest/env.sh
./psxrecomp/tools/ci/build_emitters.sh --build-dir build-win-recompiler
export PSXRECOMP_GAME="$PWD/build-win-recompiler/psxrecomp-game.exe" PSXRECOMP_BIOS="$PWD/build-win-recompiler/psxrecomp-bios.exe"
python psxrecomp/psxrecomp_cli.py generate --config game.toml --project-root . \
  --disc "disc/Road Rash 3D (USA).cue" --bios bios/SCPH1001.BIN
python psxrecomp/psxrecomp_cli.py rebuild --config game.toml --project-root . --build-dir build-win --no-pgo
build-win/Road_Rash_3D_Recompiled.exe
```

- `--bios` on `generate` builds the retail BIOS backend, needed for the full LLE boot.
- For a first build or after `generate`, use `rebuild`, not a bare `cmake --build`: only `rebuild` stages
  `overlay_toolchain/`, without which every overlay gap stays interpreted.
- Export `PSXRECOMP_GAME`/`PSXRECOMP_BIOS` so the CLI never picks stale emitters from another build folder.
- CMake caches hold absolute paths: after moving the project, delete the build folders and rebuild.
- Symlinks need admin on Windows, so `disc/` and `bios/` hold copies of the user's dump and BIOS.
- Don't switch branches in a checkout while a build runs in it.
- The CMake option `RR3D_FAST_CODE` (on) turns on three framework speed switches: `PSX_DIRECT_GUEST_MEMORY`,
  `PSX_NATIVE_STATIC_CALLS` and `PSX_NATIVE_TAIL_CHAINS`. They save 6 to 8 % CPU on the main thread in a race. They are
  part of the savestate format: a build without them refuses the savestates of a build with them, and the other way
  round. They need the generated game C, so the setup launcher is built without them. Set `RR3D_FAST_CODE`, not the
  three switches: it overwrites them.

## Build kits

The pipeline is shared: read `port-common/kit/README.md` first. This port only has the values in `packaging/port.env`,
the build options in `packaging/kit/cmake_options.txt`, the player texts and thin wrappers in `scripts/`. A kit holds no
game data, no game C and no Sony BIOS. In Git Bash:

```bash
W=<work folder>
bash scripts/build_setup_host.sh --out $W/host
bash scripts/package_source_kit.sh --platform windows-x64 --no-setup-host --out-dir $W/plain      # extract it into $W/px
bash scripts/build_kit_cache.sh --kit $W/px/RoadRash3D-<version> --out $W/cache
bash scripts/package_source_kit.sh --platform windows-x64 --setup-host $W/host --kit-cache $W/cache --out-dir $W/dist
bash scripts/check_release_assets.sh $W/dist
python scripts/check_kit_options.py
```

- `linux-x64` and `macos-universal` need neither the setup launcher nor the cache.
- A kit is packed from the commit. `--allow-dirty` packs the working copy, for local tests only. Do not change a file
  between the cache and the last kit: the cache belongs to one exact tree.
- CMake looks for marker texts in the generated game C when the speed switches are on. The stand-in files of
  `port-common/kit/build_kit_cache.sh` hold these texts.
- Player builds use link-time optimisation on Windows. In a race they need about 14 % less CPU than `build-win`.

## Test runs

- Release builds open the debug TCP server only with `PSX_DEBUG_SERVER=1`. It takes one JSON command per
  connection. Runtime flags: `--headless`, `--no-launcher`, `--bios`, `--disc`, `--debug-port`; there is no
  `--help`, and an unknown flag launches the game. `PSX_BIOS_HLE=0` gives the full LLE BIOS boot.
- **Ports: Road Rash 3D uses 5500-5599.** Codex: 5550-5569. Copilot: 5570-5579. OpenCode: 5580-5589. Claude uses
  the rest. Freebuff starts no game and has no port. Other ports: Duke Nukem: Land of the Babes 5200-5299, Spider-Man
  4900-4999, Circuit Breakers 4800-4899, Porsche Challenge 4700-4799, SF1 4600-4699, SF2 4500-4599, SF3 43xx/44xx.
  Give each agent or worktree its own port, and check that the listener is the process you started.
- **Muted, controller-blocked test runs.** Set `SDL_AUDIO_DRIVER=dummy` and `SDL_AUDIODRIVER=dummy`, and block a
  connected pad from feeding hidden runs: `SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=0 SDL_XINPUT_ENABLED=0
  SDL_JOYSTICK_RAWINPUT=0 SDL_JOYSTICK_HIDAPI=0 SDL_JOYSTICK_WGI=0 SDL_DIRECTINPUT_ENABLED=0
  SDL_JOYSTICK_DIRECTINPUT=0 SDL_JOYSTICK_GAMEINPUT=0`.
- At most two copies of the game at once. Only stop processes you started.
- The run report (`psx_last_run_report.json` beside the exe) has `overlay_loader.disp_native` / `disp_interp`: the
  quick measure of how much game code ran interpreted. Read it from a default (HLE) boot: a full LLE boot counts
  mostly BIOS kernel code. `screenshot_file` (`path`) saves the native frame.

## Beetle PSX reference

`psx-beetle` (Beetle PSX standalone with the framework's hook patches) runs the same disc with the same JSON debug
protocol. Build it with `psxrecomp/tools/build_oracle.sh`; the local copy is in `analysis/oracle/` (gitignored). Give
it its own `--port`. Beetle ignores `quit`, so stop the process you started. Two races never play out the same on both
sides, because the pads are read at different ticks: compare at the same race clock.

## Layout

- `disc/` (gitignored): the disc's `.cue` and `.bin` files, and the files the probe extracted.
  `bios/SCPH1001.BIN` (gitignored).
- `analysis/` (gitignored): files extracted from the disc, run reports, screenshots, local scripts. Never commit.
- `game.toml`, `game_options.toml`, `symbols.toml`, `psx_symbols.h`, `seeds/`, `codegen_setup.c`,
  `codegen_setup.h`, `catalog_identity.json`, `disc_probe.json`, `.recomp.json`, `framework_pins.txt`,
  `CMakeLists.txt`: title config and scaffold-generated files; edit by hand as evidence comes in.
  `psx_symbols.h` comes from `tools/sync_symbols.py` and `symbols.toml`.
- `generated/` (gitignored): recompiled game C, produced locally from the player's own disc. Never committed, never
  hand-edited.
- `mods/preloaded/`: option packages, `rr3d.enhancement.smooth-motion`, `rr3d.enhancement.widescreen`,
  `rr3d.enhancement.distant-models`, `rr3d.enhancement.geometry`, `rr3d.enhancement.controls` and
  `rr3d.enhancement.quick-attack`.
- `port-common/`: shared code of these ports (submodule: `thypirate/psx-port-common`, branch `main`).
- `src/`: this port's own code. `tests/`: tests that need no disc.
- `assets/`: the app icon, drawn by `tools/icon/draw_icon.py` (see `assets/ICON_SOURCE.md`), and the README picture.
- `packaging/`: the build kit's values (`port.env`), build options and player texts.
  `scripts/`: thin wrappers around the shared kit scripts in `port-common/kit/`, and the start check `smoke_boot.py`.
- `.github/workflows/`: the kit release and its check, manual only. Their pin must be the commit of `port-common/`: move
  both in one commit. `.github/ISSUE_TEMPLATE/`: the bug form.
- `CHANGELOG.md`: its version section becomes the release notes. `docs/RELEASING.md`: how to release. `docs/TESTING.md`:
  the variables for test runs.
- `recomplauncher.json`: the profile for RecompLauncher.
- `VERSION`: the only place for the version. `LICENSE`: MIT for this project's own code. `LICENSE-PolyForm.md`: the
  PolyForm Noncommercial files from the PSXRecomp template.

## Rules

- **Never commit** disc images, the BIOS, files extracted or unpacked from the disc, runtime dumps, savestates,
  `generated/`, `evidence/`, `analysis/`, build trees, zips, `scratchpad.md`, `plan.md`, `why.md` or
  `SKILL-FEEDBACK.md`. Committed paths are repo-relative, never absolute.
- **Framework rules apply** (`psxrecomp/CLAUDE.md`): faithful core over per-game hacks, no printf debugging or log
  files (use the debug server), unknown is acceptable, guessing is not. `psxrecomp/AGENTS.md` (Beads, the upstream
  author's local paths) is the upstream author's machine setup and does not apply here. Framework fixes go only to
  the fork `thypirate/psxrecomp`, on their own branch with a PR into `main`, never upstream, never as patch files
  here.
- **Evidence over inference.** A finding cites an address plus a debug-server observation or a disassembly
  reference; mark each line O (observed) or I (inferred). Anything else is an open question.
- **Same feel.** Stable and complete first. Then other options, each with a switch
  back to the original look. No longer view distance: it would collide with the painted hills. 60 fps is the limit: no
  faster mode. No change to how the bikes handle. No new effects, no AI art or upscales, no new models, no official
  art (logo, cover, box art) in the repo, README or kits, no online play, no two-player mode.
- **Roles.** Claude and Codex plan and review. Only Codex refines. GitHub Copilot, OpenCode, Claude and Codex can
  implement. Other agents work only from a brief that names them. Copilot, OpenCode and every other outside agent
  get public source only: no disc, BIOS, savestates, `generated/` or `analysis/`. Claude does all work that needs
  the disc and writes the facts into the brief.
- **Branches and commits.** Every fix, feature or chore gets its own new branch from `main`. Commit only after the
  owner has tested and OK'd the change; push and open PRs only when asked (push the fork first when the submodule
  pointer moved). Subjects `feat: …`, `fix: …`, `chore: …`; the body says why and gives the evidence. PRs are merged
  with merge commits; afterwards, offer to delete the branch.
- **Remote.** GitHub `thypirate/road-rash-3d-recomp` (public). Non-commercial use only: players bring their own disc
  and BIOS.

## Conventions

- `scratchpad.md` (local) is the running log: baseline facts, findings, decisions, open questions, and a "Session
  handoff" at the top. `plan.md` (local) holds the phases and the next steps. Read both first; update both after every
  change or decision.
- **Learn from the earlier ports** for framework and build work: Porsche Challenge
  (`thypirate/porsche-challenge-recomp`), the Syphon Filter ports (`thypirate/syphon-filter-1-recomp`,
  `-2-recomp`, `-3-recomp`), Circuit Breakers (`thypirate/circuit-breakers-recomp`) and Duke Nukem: Land of
  the Babes. Their framework work and build recipe carry over; their hook sites, byte patterns and addresses do
  not. Find every hook site in this game from its own code.
- Bump a submodule deliberately and record why in `scratchpad.md`. The submodule pointers are the only record of the
  framework commits.
- Python that reads disc data runs with `-I`; extractor output goes in `analysis/`, never next to scripts.
