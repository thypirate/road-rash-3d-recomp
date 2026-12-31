/* Road Rash 3D: Widescreen (rr3d.enhancement.widescreen).
 *
 * The framework shows more at the left and right of the 384 x 240 picture. The game itself leaves out what is outside
 * its own 4:3 view. While a race is shown, this plugin moves those limits out by the same margin:
 *   - road pieces: two tests compare 21 * |x| with 16 * z, the edge of the 4:3 view, and each corner gets a mark when
 *     it is outside the picture. Faces near the camera are split, and each new corner gets its own mark. What is nearer
 *     than 60 is left out; a wider view sees a wall beside the camera from nearer on;
 *   - the sky: a coloured quad of 384 pixels, and eight pieces of the cloud ring;
 *   - the painted far hills: a ring of 96 columns. The game keeps the 22 columns in front of the camera in video memory
 *     and draws them. A wider view needs some more on each side.
 * All of this is drawing only. The HUD stays in the middle. At 4:3 the margin is 0, and the sky quad gets the corners
 * that the game gives it. */
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "rr3d.widescreen"

#define SCREEN_W 384
#define RIGHT_MARK 1u
#define LEFT_MARK 2u
#define SIDE_MARKS (RIGHT_MARK | LEFT_MARK)
#define ROAD_X_SCALE 21
#define ROAD_Z_SCALE 16
#define NEAR_MARK 8u
#define NEAR_LIMIT 60       /* a face with all its corners nearer than this is left out */
#define DEPTH_POINTER 2484u /* + $gp: 16 bytes for each corner, the depth at + 8 */
#define SIDES_POINTER 2904u /* + $gp: one byte for each corner with its marks */

/* The far hills: a record behind a pointer in the small data area ($gp + 2664). Halfwords, unless noted. */
#define HILLS_POINTER 2664u
#define HILLS_SHOWN 26u  /* which hills are in video memory; -1 = none */
#define HILLS_PLACES 48u /* pieces of 16 lines that fit into video memory */
#define HILLS_FIRST 56u  /* first and last column in view */
#define HILLS_LAST 58u
#define HILLS_COUNT 176u /* bytes: pieces in each column */
#define COLUMNS 96
#define VIEW_COLUMNS 22
#define COLUMN_DEGREES (360.0 / COLUMNS)
#define COLUMN_BIAS 0.8 /* Round up once the uncovered fraction reaches a fifth of a column. */
#define NO_HILLS (-1)

static int s_active;
static atomic_int s_race; /* a wide race is on the screen, also behind the pause menu; the debug thread reads it */
static int s_extra; /* columns added on each side for the hills in video memory */
static int s_extra_wish = -1;
static atomic_int s_shown_margin, s_shown_extra, s_shown_wish;

static uint32_t half(uint32_t a) { return psx_mod_read_half(a); }

/* Pixels added on each side: one sixth of the displayed width at 16:9 (61 observed in races), 137 at 21:9. */
static int margin(void) {
    const int m = s_active ? (int)psx_mod_widescreen_view_x_margin() : 0;
    return m > 0 ? m : 0;
}
static int race_shown(void) { return s_race; }

/* ---- road pieces ---- */

/* The game multiplies this x by 21 next. A smaller x moves the edge of the view out. */
static uint32_t pull_in(uint32_t x, int m) {
    return (uint32_t)((int64_t)(int32_t)x * (SCREEN_W / 2) / (SCREEN_W / 2 + m));
}
/* A wall beside the camera reaches the edge of the picture at a smaller depth when the view is wider. With the game's
 * own limit it ends inside the added strip, and what is behind it shows. */
static int near_limit(int m) { return NEAR_LIMIT * (SCREEN_W / 2) / (SCREEN_W / 2 + m); }

/* 0x80030980: adjust $a1 before the original shift starts the road piece test. */
static void piece_corner(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const int m = margin();
    if (m) cpu->gpr[5] = pull_in(cpu->gpr[5], m);
}
/* 0x80030994: $v0 = this corner of the piece is too near ($v1 = 16 * its depth) */
static void piece_near(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const int m = margin();
    if (m) cpu->gpr[2] = (int32_t)cpu->gpr[3] < ROAD_Z_SCALE * near_limit(m);
}
/* 0x80030B44: adjust $v1 before the same test for part of a piece. Its own near limit lies behind the camera. */
static void part_corner(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const int m = margin();
    if (m) cpu->gpr[3] = pull_in(cpu->gpr[3], m);
}

/* 0x80024EFC: the corners of a road piece are on the screen now. $s0 = how many; on the stack: their positions and one
 * byte each with the sides where they are outside: 1 = right, 2 = left (4 = below, 8 and 16 = near). The game leaves
 * out a face with all its corners outside at one side, or all of them nearer than 60. */
static void piece_corners(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const int m = margin();
    if (!m) return;
    const uint32_t places = psx_mod_read_word(cpu->gpr[29] + 16u), sides = psx_mod_read_word(cpu->gpr[29] + 20u);
    const uint32_t depths = psx_mod_read_word(cpu->gpr[28] + DEPTH_POINTER) +
                            (sides - psx_mod_read_word(cpu->gpr[28] + SIDES_POINTER)) * 16u + 8u;
    const int32_t near = near_limit(m);
    for (uint32_t i = 0; i < cpu->gpr[16]; i++) {
        uint8_t old = psx_mod_read_byte(sides + i);
        if (!(old & (SIDE_MARKS | NEAR_MARK))) continue;
        if ((old & NEAR_MARK) && (int32_t)psx_mod_read_word(depths + i * 16u) >= near) old &= (uint8_t)~NEAR_MARK;
        const int x = (int16_t)half(places + i * 4u);
        const unsigned side = x < -m ? LEFT_MARK : x > SCREEN_W + m ? RIGHT_MARK : 0u;
        psx_mod_write_byte(sides + i, (uint8_t)((old & ~SIDE_MARKS) | side));
    }
}

/* A face near the camera is split into smaller ones. Ten places then mark a new corner ($v0 = its x, 16 bits). The game
 * keeps "x is negative" in a register (0 or 1), and its next instruction asks whether x is in 0..384. If so, the mark is
 * that register, always 0 at 4:3, else the register + 1: 1 = right, 2 = left. In a wide picture x can be negative and
 * inside. Moving only the limit would mark such a corner "right", and a face with all its corners in the added left
 * strip would be left out. So both answers are set here for the wide picture. */
static void new_corner(struct CPUState* cpu, int negative) {
    const int m = margin();
    if (!m) return;
    const int x = (int16_t)cpu->gpr[2];
    cpu->gpr[negative] = x < -m;
    cpu->gpr[2] = x < -m || x > SCREEN_W + m ? 0xFFFFu : 0u; /* outside or inside for the game's own test */
}
static void new_corner_a2(struct CPUState* cpu, uint32_t a) { (void)a; new_corner(cpu, 6); }
static void new_corner_a3(struct CPUState* cpu, uint32_t a) { (void)a; new_corner(cpu, 7); }
static void new_corner_t2(struct CPUState* cpu, uint32_t a) { (void)a; new_corner(cpu, 10); }
static const struct {
    uint32_t at;
    PSXModFunctionEntryCallback hook; /* named after the register with "x is negative" */
} NEW_CORNERS[] = {
    {0x800281F4u, new_corner_a3}, {0x800286DCu, new_corner_a2}, {0x80028C38u, new_corner_a2},
    {0x800290ACu, new_corner_t2}, {0x8002C7F0u, new_corner_t2}, {0x8002C9F4u, new_corner_t2},
    {0x8002CBC4u, new_corner_t2}, {0x8002D500u, new_corner_t2}, {0x8002D704u, new_corner_t2},
    {0x8002D8D4u, new_corner_t2},
};

/* The same places ask before that whether the new corner is nearer than 60 ($v0 = its depth). */
static void new_corner_near(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const int m = margin();
    if (m && (int32_t)cpu->gpr[2] >= near_limit(m) && (int32_t)cpu->gpr[2] < NEAR_LIMIT) cpu->gpr[2] = NEAR_LIMIT;
}
static const uint32_t NEW_CORNERS_NEAR[] = {
    0x800281D4u, 0x800286BCu, 0x80028C18u, 0x8002908Cu, 0x8002C7D0u,
    0x8002C9D4u, 0x8002CBA4u, 0x8002D4E0u, 0x8002D6E4u, 0x8002D8B4u,
};

/* ---- sky ---- */

/* 0x80020300, the coloured quad: $a0 = its corners, clockwise from the top left */
static void sky_quad(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const int m = margin();
    for (uint32_t i = 0; i < 4u; i++) {
        const int x = i == 1u || i == 2u ? SCREEN_W + m : -m;
        psx_mod_write_half(cpu->gpr[4] + i * 4u, (uint16_t)x);
    }
}
/* Two corners of a cloud piece are both outside at the same side ($a0, not 0 = leave the piece out). */
static uint32_t both_outside(uint32_t p, uint32_t q, int m) {
    const int32_t x = (int16_t)half(p), y = (int16_t)half(q);
    return (x < -m && y < -m) || (x > SCREEN_W + m && y > SCREEN_W + m);
}
static void clouds_first(struct CPUState* cpu, uint32_t a) { /* 0x80020054: $sp+16, $sp+20 -> $a0 */
    (void)a;
    const int m = margin();
    if (m) cpu->gpr[4] = both_outside(cpu->gpr[29] + 16u, cpu->gpr[29] + 20u, m);
}
static void clouds_next(struct CPUState* cpu, uint32_t a) { /* 0x800200E8: $s1, $a2 -> $a0 */
    (void)a;
    const int m = margin();
    if (m) cpu->gpr[4] = both_outside(cpu->gpr[17], cpu->gpr[6], m);
}

/* ---- far hills ---- */

/* Columns to add on each side: 3.75 degrees each. The game's 22 columns leave little room at the 4:3 edge. */
static int columns_wanted(int m) {
    if (m <= 0) return 0;
    const double edge = (double)ROAD_Z_SCALE / ROAD_X_SCALE, degrees = 57.29577951308232;
    const double wide_edge = edge * (SCREEN_W / 2 + m) / (SCREEN_W / 2);
    return (int)((atan(wide_edge) - atan(edge)) * degrees / COLUMN_DEGREES + COLUMN_BIAS);
}
/* As many as fit into video memory wherever the camera looks. The game loads hills in pairs of columns. */
static int columns_that_fit(uint32_t hills, int extra) {
    const int places = (int16_t)half(hills + HILLS_PLACES);
    for (; extra > 0; extra--) {
        const int width = VIEW_COLUMNS + 2 * extra + 2;
        int most = 0;
        for (int first = 0; first < COLUMNS; first++) {
            int sum = 0;
            for (int i = 0; i < width; i++) {
                sum += psx_mod_read_byte(hills + HILLS_COUNT + (uint32_t)((first + i) % COLUMNS));
            }
            if (sum > most) most = sum;
        }
        if (most < places) break;
    }
    return extra;
}
static void set_view(uint32_t hills, int first) { /* first = the game's own first column */
    psx_mod_write_half(hills + HILLS_FIRST, (uint16_t)((first + COLUMNS - s_extra) % COLUMNS));
    psx_mod_write_half(hills + HILLS_LAST, (uint16_t)((first + VIEW_COLUMNS - 1 + s_extra) % COLUMNS));
}
static uint32_t hills_record(const struct CPUState* cpu) {
    return psx_mod_read_word(cpu->gpr[28] + HILLS_POINTER);
}
/* 0x800214EC: widen the freshly calculated range in the record reached through $gp. */
static void hills_view(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const uint32_t hills = hills_record(cpu);
    const int wish = columns_wanted(margin());
    if (wish != s_extra_wish) { /* another width, or a savestate. A wider view loads the hills again. */
        s_extra_wish = wish;
        s_extra = 0;
        s_shown_extra = 0;
        s_shown_wish = wish;
        /* The game uses this number as an index right after this hook and leaves out only -1. */
        if (wish) psx_mod_write_half(hills + HILLS_SHOWN, (uint16_t)NO_HILLS);
    }
    if (s_extra) set_view(hills, (int16_t)half(hills + HILLS_FIRST));
}
/* 0x80021628: new heights in the $gp hills record are ready before the first load. */
static void hills_new(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const uint32_t hills = hills_record(cpu);
    if (s_extra_wish < 0) return; /* a savestate was loaded between the two hooks: -1 is no width */
    const int before = s_extra, first = ((int16_t)half(hills + HILLS_FIRST) + before) % COLUMNS;
    s_extra = columns_that_fit(hills, s_extra_wish);
    s_shown_extra = s_extra;
    if (before != s_extra) set_view(hills, first);
}
/* 0x80021640: $v0 = 22 columns to load */
static void hills_load(struct CPUState* cpu, uint32_t a) {
    (void)a;
    cpu->gpr[2] += 2u * (uint32_t)s_extra;
}
/* 0x80021DB4: $v0 = columns drawn, less than 22? */
static void hills_draw(struct CPUState* cpu, uint32_t a) {
    (void)a;
    cpu->gpr[2] -= 2u * (uint32_t)s_extra;
}

/* ---- option, savestates ---- */

/* 0x80021E08, the sky: the first thing a race picture draws */
static void race_picture(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    s_race = s_active;
    s_shown_margin = margin();
}
/* 0x8003B7A0, the screen setup for a loading screen: both picture areas are black now, the added sides too. */
static void other_screen(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    s_race = 0;
}
static void forget(void) {
    s_race = s_extra = 0;
    s_extra_wish = -1;
    s_shown_margin = s_shown_extra = s_shown_wish = 0;
}
static void session_reset(void) {
    forget();
    s_active = 0;
}
static void activate(void) {
    session_reset();
    s_active = psx_mod_apply_widescreen_options("RR3D_WIDESCREEN", "RR3D_SIDE_FILL", NULL, NULL);
    if (!s_active) return;
    psx_mod_set_world_scene_predicate(race_shown);
    psx_mod_set_world_scene_uses_mdec(1); /* the hills are stored like movie pictures and load while the camera turns */
}
static int command(const char* args, char* reply, int cap) {
    (void)args;
    if (!reply || cap <= 0) return 0;
    const int n = snprintf(reply, (size_t)cap, "{\"race\":%d,\"margin\":%d,\"hills_extra\":%d,\"hills_wanted\":%d}",
                           race_shown(), (int)s_shown_margin, (int)s_shown_extra, (int)s_shown_wish);
    return n < cap ? n : cap - 1;
}

PSX_MOD_CONSTRUCTOR(rr3d_register_widescreen) {
    (void)psx_mod_register_command("rr3d_widescreen", command);
    (void)psx_mod_register_session_reset_plugin(ID, session_reset);
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_savestate_plugin(ID, forget);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80021E08u, race_picture);
    (void)psx_mod_register_instruction_plugin(ID, 0x8003B7A0u, 0x3C04800Cu, other_screen);
    (void)psx_mod_register_instruction_plugin(ID, 0x80030980u, 0x00051080u, piece_corner);
    (void)psx_mod_register_instruction_plugin(ID, 0x80030994u, 0x00023880u, piece_near);
    (void)psx_mod_register_instruction_plugin(ID, 0x80030B44u, 0x00031080u, part_corner);
    (void)psx_mod_register_instruction_plugin(ID, 0x80024EFCu, 0x8F8209C8u, piece_corners);
    for (size_t i = 0; i < sizeof NEW_CORNERS / sizeof NEW_CORNERS[0]; i++) { /* sltiu $v0, $v0, 385 */
        (void)psx_mod_register_instruction_plugin(ID, NEW_CORNERS[i].at, 0x2C420181u, NEW_CORNERS[i].hook);
    }
    for (size_t i = 0; i < sizeof NEW_CORNERS_NEAR / sizeof NEW_CORNERS_NEAR[0]; i++) { /* slti $v0, $v0, 60 */
        (void)psx_mod_register_instruction_plugin(ID, NEW_CORNERS_NEAR[i], 0x2842003Cu, new_corner_near);
    }
    (void)psx_mod_register_instruction_plugin(ID, 0x80020300u, 0xA482000Eu, sky_quad);
    (void)psx_mod_register_instruction_plugin(ID, 0x80020054u, 0xAFA40018u, clouds_first);
    (void)psx_mod_register_instruction_plugin(ID, 0x800200E8u, 0xACA40000u, clouds_next);
    (void)psx_mod_register_instruction_plugin(ID, 0x800214ECu, 0x3C11800Cu, hills_view);
    (void)psx_mod_register_instruction_plugin(ID, 0x80021628u, 0x8F830A68u, hills_new);
    (void)psx_mod_register_instruction_plugin(ID, 0x80021640u, 0xA4620026u, hills_load);
    (void)psx_mod_register_instruction_plugin(ID, 0x80021DB4u, 0x28420016u, hills_draw);
}
