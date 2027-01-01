cmake_minimum_required(VERSION 3.20)
set(PSXRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/psxrecomp" CACHE PATH
    "Path to psxrecomp")
if(NOT EXISTS "${PSXRECOMP_ROOT}/runtime/runtime.cmake")
    message(FATAL_ERROR
        "PSXRecomp runtime is missing: ${PSXRECOMP_ROOT}/runtime/runtime.cmake\n"
        "This project expects the psxrecomp framework checkout at ${PSXRECOMP_ROOT}.\n"
        "Run: git submodule update --init --recursive\n"
        "If psxrecomp/ is not a submodule, set -DPSXRECOMP_ROOT=<path-to-psxrecomp>.")
endif()

project(Road_Rash_3D LANGUAGES C CXX)

option(RR3D_SETUP_HOST "Build the setup launcher (no game C; first-run generate + rebuild wizard)" OFF)
include("${CMAKE_CURRENT_SOURCE_DIR}/port-common/cmake/port_setup.cmake")
psx_port_setup(RR3D_SETUP_HOST RoadRash3D)

# The framework's three speed switches: direct memory access and direct calls between the recompiled functions. They need
# the generated game C, so the setup launcher and a checkout without it build without them. They are part of the savestate
# format: a build with them refuses savestates of a build without them, and the other way round.
option(RR3D_FAST_CODE "Use the framework's faster code paths for the game code" ON)
set(_rr3d_fast OFF)
if(RR3D_FAST_CODE AND NOT RR3D_SETUP_HOST AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/SLUS_005.24_dispatch.c")
    set(_rr3d_fast ON)
endif()
foreach(_switch PSX_DIRECT_GUEST_MEMORY PSX_NATIVE_STATIC_CALLS PSX_NATIVE_TAIL_CHAINS)
    set(${_switch} ${_rr3d_fast} CACHE BOOL "Set by RR3D_FAST_CODE" FORCE)
endforeach()

include("${PSXRECOMP_ROOT}/runtime/runtime.cmake")

# This project's own mod catalog. The FRAMEWORK stages it -- together with its
# builtin psx.* packages -- into <exe-dir>/mods/bundled, and refuses to
# configure if a catalog exists here but is not declared. Shared Internal
# Resolution is included even with a builtin allowlist, enabled at 4x on fresh
# profiles, with 1x..32x choices; do not supply a title-local copy of that id.
# Never copy the catalog by hand: five titles did, and framework 4cc04be3's rename of the staged
# directory broke all five silently (bead beads-eio.3.101).
set(PSX_PRELOADED_MODS "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded")
if(NOT IS_DIRECTORY "${PSX_PRELOADED_MODS}")
    set(PSX_PRELOADED_MODS "NONE")
endif()

psxrecomp_add_game_runtime(psx-runtime
    PRELOADED_MODS_DIR "${PSX_PRELOADED_MODS}"
    # Setup launcher only: its exe name and the setup wizard (psx_port_setup, above).
    ${PSX_PORT_SETUP_ARGS}
    WINDOW_TITLE "Road Rash 3D Recompiled"
    DEFAULT_GAME_CONFIG_PATH "game.toml"
    # The player count and the PGXP flavour are part of the savestate format: set from the start.
    MAX_PLAYERS 1
    PGXP
    # No LAUNCHER_BOXART: the launcher ships no cover art and draws its placeholder.
    APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/psxrecomp.ico"
    # Game C from psxrecomp_cli.py generate: local only, never committed (it is derived from the disc).
    # -DPSXRECOMP_REQUIRE_GAME_C=ON makes a checkout without it fail instead of building a setup host.
    GEN_MARKER "generated/SLUS_005.24_dispatch.c"
    GEN_FULL_GLOB "generated/SLUS_005.24_full_*.c"
    EXTRAS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_smooth.c" "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_riders.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_widescreen.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_models.c" "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_geometry.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_sort.c" "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_smoke.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_controls.c" "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_attack.c"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/rr3d_game_menu.c"
)

# Stage game.toml, game_options.toml and HOW_TO_RUN.txt next to the exe for direct starts from the build folder.
psx_port_stage_configs(psx-runtime)

# The in-game menu, save states and launcher in the style of the game's menus, drawn by the shared code
# (port-common/menu, MIT; the fonts are Courier Prime and Yanone Kaffeesatz, SIL OFL). src/rr3d_game_menu.c hands it to
# recomp-ui.
include("${CMAKE_CURRENT_SOURCE_DIR}/port-common/cmake/menu.cmake")
psx_port_add_menu_look(psx-runtime road_rash courierprime_bold yanonekaffeesatz_bold)
