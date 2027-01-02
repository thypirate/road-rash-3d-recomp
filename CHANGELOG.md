# Changelog

This file lists notable changes to the Road Rash 3D port, for players and
contributors.

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).
Releases are build kits and, since 0.3.0, a translation pack for Windows. They are on the GitHub Releases page.

## [Unreleased]

## [0.3.0] - 2027-01-02

### Added

- **Translation pack, a second download for Windows.** It makes the game from your own disc, without build tools or a
  network connection. Unpack it, start `RoadRash3D.exe`, pick your `.cue` file and press **Translate and play**.
  - A window shows the progress and the time left. Cancel keeps the finished part, and the next try continues there.
  - It took about a minute on a PC with 16 threads. Slower PCs need longer. Later starts go straight to the game.
  - The zip is 109 MB. Allow about 2 GB of disk space, and about 2.3 GB of free memory while it translates.
  - The game runs as fast as one made with the build kit.
  - It holds no game code, disc data or Sony BIOS. It checks the disc and refuses other versions.
  - It needs a `.cue` file with its `.bin`. A `.chd` file does not work yet.
  - It has the OpenGL and Software renderers, not Vulkan.
  - The build kits for Windows, Linux and macOS stay.

### Changed

- The setup window no longer asks GitHub for a new version. Only the launcher of the finished game does.
- The new-version notice has higher buttons.
- **Framework updated to PSXRecomp ac4d2819.** Nothing changes in the game itself. Save to the memory card before the
  update: a save state loads only in the build that made it.
- Only in builds made with the Vulkan SDK: the Vulkan renderer now follows Vulkan's order rules, and the Vulkan checker
  reports no more faults. Vulkan is not tested in races of this game. OpenGL is the default.

### Known limits

- The translation pack was tested on one Windows PC, also limited to 4 of its 16 threads. Slower PCs, a PC with 8 GB of
  memory and an ordinary hard disk are not tested. Please
  [report a problem](https://github.com/thypirate/road-rash-3d-recomp/issues/new?template=bug_report.yml) if you find
  one.

## [0.2.0] - 2027-01-02

### Added

- New app icon: a rider on a motorcycle, drawn for this port.
- The launcher tells you when a new version is out. It asks GitHub at most once a day and downloads nothing.
  You can turn it off under Settings, General. You first see it when a version after 0.2.0 comes out.

### Fixed

- **Vulkan: changing the size of the widescreen picture can no longer hang the game** or upset the graphics driver.
  After a serious graphics error, the picture stops while the game keeps running instead of crashing. Only builds made
  with the Vulkan SDK installed have the Vulkan renderer. Vulkan is not tested with this game. OpenGL is the default
  and never had this fault.

### Changed

- **Framework updated to PSXRecomp 0e452d02.** Nothing changes in the game itself. Save to the memory card before the
  update: a save state loads only in the build that made it.

## [0.1.0] - 2027-01-01

First release.

### Added

- **Build kits.** A build kit builds the game on your computer from your own
  disc (USA, SLUS-00524). On Windows, use `RoadRash3D.exe` or
  `Build_From_Disc.cmd`; on Linux and macOS, `build_from_disc.sh`. It holds no
  game data, no game code and no Sony BIOS. The free OpenBIOS is used unless you
  add your own SCPH-1001 dump.
- **Smooth Motion.** Races run at up to 60 fps; the original varies, usually
  from 22 to 28. The race keeps its original speed. Riders and wheels move
  smoothly, too. Menus and movies keep their own rhythm.
- **Widescreen.** Races show more of the road, the hills and the sky at the
  sides: 16:9 by default, with 21:9 and the original 4:3 as choices. Menus and
  movies stay 4:3.
- **Distant Models.** Rivals and people on foot keep better models up to about
  57 metres, and traffic cars at every distance. Towns and land keep their
  roofs, signs and trees as far as the game has loaded them.
- **Steady Geometry.** Road lines stay straight and do not jump, textures do not
  bend, and bikes and riders do not flicker. The road far away shimmers less, and
  tyre smoke is soft instead of blocky. It needs a little more processor time.
- **Analog Controls.** The left stick steers gradually, the right trigger
  accelerates and the left trigger brakes. A click of the left stick zooms back,
  a click of the right stick looks back. The D-pad and the other buttons work as
  before. With manual gears the triggers change gear, and the right stick
  accelerates and brakes.
- **Quick Attack.** Your rider punches, kicks and swings a weapon 1.5 times as
  fast, so the next attack can follow sooner. Each hit does the same damage, and
  rivals keep their speed.
- **Game menu** in the style of the game. F10, or Select and a click of the left
  stick, opens it. It has the display, graphics and sound settings and all six
  options above. Of these six, only the aspect ratio restarts the game. You
  return to the same scene.
- **Save states.** F7, or Select + R1, opens 12 slots with pictures. A save
  state loads only in the build that made it; memory cards always carry over.
- **Launcher** in the same style. It can switch all six options back to the
  original, and so can the game menu.

### Known limits

- Nobody has finished a full playthrough yet.
- New stretches of road still appear far ahead when the game loads them.
- Details can come late when a texture is still loading.
- A save state made in the pause menu shows 4:3 until the race goes on.
- At 21:9 a hair-thin light line can show on a near hill on level 2.
- A thin light line between the rear tyre and the fender can come and go as
  the wheel turns.
- Not tested yet: winning a level, a full memory card, resolutions above 4 times
  the original, slower PCs, the Software and Vulkan renderers, and the game on
  Linux and macOS.
