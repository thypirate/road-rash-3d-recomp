/* The menu look, save states and launcher of Road Rash 3D. The pictures come from port-common/menu; this file holds the
 * rows for the options of this port. Ids and values must match mods/preloaded/packages. */
#if defined(RECOMP_LAUNCHER) && defined(__has_include)
#if __has_include("recomp_ui_psx_menu.h") && __has_include("psx_menu_host.h")
#include "common/launcher_look.h"
#include "menu_looks.h"
#include "mod_plugins.h"
#include "psx_menu_host.h"
#include "psx_savestate_menu.h"
#include "recomp_ui_psx_menu.h"

static const char* const k_rate[] = {"Original", "Smooth 60 fps"};
static const char* const k_rate_values[] = {"original", "smooth"};
static const char* const k_aspect[] = {"4:3", "16:9", "21:9"};
static const char* const k_aspect_values[] = {"4_3", "16_9", "21_9"};
static const char* const k_models[] = {"Original", "Detailed"};
static const char* const k_models_values[] = {"original", "detailed"};
static const char* const k_geometry[] = {"Original", "Steady"};
static const char* const k_geometry_values[] = {"original", "steady"};
static const char* const k_controls[] = {"Original", "Modern"};
static const char* const k_controls_values[] = {"original", "modern"};
static const char* const k_attack[] = {"Original", "Quick"};
static const char* const k_attack_values[] = {"original", "quick"};

static const RecompUiPsxMenuRow k_rows[] = {
    {.page = "Game", .label = "Frame rate",
     .help = "Smooth shows races at 60 fps. Original varies, usually 22 to 28 fps.",
     .choices = k_rate, .choice_count = 2, .package = "rr3d.enhancement.smooth-motion",
     .feature = "smooth-motion", .option = "frame_rate", .values = k_rate_values},
    {.page = "Game", .label = "Aspect ratio",
     .help = "Wider view in races. Needs a restart.",
     .choices = k_aspect, .choice_count = 3, .package = "rr3d.enhancement.widescreen",
     .feature = "widescreen", .option = "aspect", .values = k_aspect_values},
    {.page = "Game", .label = "Distant models",
     .help = "Detailed keeps far towns, riders and cars detailed.",
     .choices = k_models, .choice_count = 2, .package = "rr3d.enhancement.distant-models",
     .feature = "distant-models", .option = "distant_models", .values = k_models_values},
    {.page = "Game", .label = "Attack speed",
     .help = "Quick makes your punches and kicks 1.5 times as fast.",
     .choices = k_attack, .choice_count = 2, .package = "rr3d.enhancement.quick-attack",
     .feature = "quick-attack", .option = "attack_speed", .values = k_attack_values},
    /* Takes the place of the common PGXP row, whose key it names: here the Steady Geometry plugin does that work. */
    {.page = "Graphics", .label = "Steady geometry", .key = "graphics.pgxp",
     .help = "Road lines do not jump and bikes do not flicker.",
     .choices = k_geometry, .choice_count = 2, .package = "rr3d.enhancement.geometry",
     .feature = "geometry", .option = "geometry", .values = k_geometry_values},
    {.page = "Controls", .label = "Gamepad",
     .help = "Modern steers with the stick, and the triggers are throttle and brake.",
     .choices = k_controls, .choice_count = 2, .package = "rr3d.enhancement.controls",
     .feature = "controls", .option = "controls", .values = k_controls_values},
};

PSX_MOD_CONSTRUCTOR(rr3d_register_game_menu) {
    recomp_ui_psx_menu_set_look(port_menu_look_road_rash(k_rows, (int)(sizeof k_rows / sizeof k_rows[0])));
    (void)psx_menu_set_provider(recomp_ui_psx_menu_provider());
    psx_savestate_menu_set_painter(port_savestate_look_road_rash());
    recomp_launcher_set_look(port_launcher_look_road_rash());
}
#endif
#endif
