/* Road Rash 3D: Smooth Motion (rr3d.enhancement.smooth-motion), 60 pictures a second in races.
 *
 * The race has no fixed picture rate. A turn of its loop (0x8001F634) draws what the turn before prepared, steps the race
 * by elapsed time (300 ticks a second), then prepares the next picture. On the PS1 a turn takes two or three
 * screen refreshes. "Smooth" lets each turn take one refresh and steps the race in every second turn:
 *   - a real turn steps the race by two refreshes, the usual step. Then positions and rotations in RAM are
 *     set halfway between this step and the one before, and the game prepares and draws that with its own code. At the
 *     HUD call the real values go back, before any race code runs.
 *   - the turn between gets no time and reads no pads. It prepares the picture of the step itself.
 * So the race steps as in the original, aiming for 30 steps a second. Steps of one refresh caused more crashes.
 * More pictures need a faster CPU and GPU than the PS1 has. Only races use them. Menus keep normal speed.
 * Things that step once a picture, whatever the time (smoke, HUD), hold still in the turn between. Wheels take half of
 * their step in each of the two turns. src/rr3d_riders.c smooths the riders. */
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "rr3d_blend.h"
#include "rr3d_smooth.h"

#define ID "rr3d.smooth"

#define RACE_PAD_RETURN 0x1F784u /* physical address */
#define SMOKE_RANDOM_RETURN 0x80033508u
#define WHEEL_TYPE 5u
#define FAST_GPU_SCALE 64u

#define MODE 0x8010F640u       /* 1 = race runs */
#define WARM_UP 0x8010F643u    /* not 0 = the first turns after loading */
#define TIME 0x8010F644u       /* ticks since the start of the game */
#define RACE_CLOCK 0x8010F648u
#define ELAPSED 0x8010F64Cu    /* ticks for this step */
#define LAST_TIME 0x800C20C8u  /* TIME at the turn before */
#define HUD_COUNT 0x800C19C0u  /* blinking parts of the HUD */
#define SOUND_COUNT 0x800C235Cu /* a sound check at every eighth picture */

/* An object holds its position, its rotation and its eight corners (for the shadow) in the world. */
#define OBJECTS_LO 0x800C5F28u
#define OBJECTS_HI 0x800D8400u
#define BIKES 0x800C5F28u
#define CAMERA 0x800D7F40u
#define POSITION 0x1C0u
#define ROTATION 0x1CCu
#define CORNERS 0x160u
#define BIKE_POINT_A 0x218u
#define BIKE_POINT_B 0x370u
#define CAMERA_HEADING 0x304u
#define CAMERA_VIEW 0x318u
static const struct { uint32_t base, stride, count; } POOL[] = {
    {BIKES, 0x4ACu, 18u},       {0x800CB348u, 0x26Cu, 18u}, {0x800CDEF8u, 0x214u, 16u}, {0x800D0048u, 0x264u, 14u},
    {0x800D21D8u, 0x24Cu, 4u},  {0x800D2B18u, 0x200u, 6u},  {0x800D3728u, 0x1E4u, 4u},
};
/* Maximum undo words: 32 for each of the 80 objects, 6 more for each of the 18 bikes, 9 for the camera.
 * tests/rr3d_smooth_test.c moves everything at once to check this number. */
#define UNDO_MAX (80u * 32u + 18u * 6u + 9u)

uint8_t* memory_get_ram_ptr(void);

/* The debug server requests changes and samples independent counters on another thread. */
static atomic_int s_want, s_on;       /* the option, and what is in use: they change over between two turns */
static int s_stepped, s_between;      /* the turn before stepped the race; this turn is the one between */
static uint8_t s_before[OBJECTS_HI - OBJECTS_LO]; /* the objects before the step */
static uint32_t s_undo[UNDO_MAX][2], s_undos;     /* address and real value */
static uint32_t s_time_kept, s_clock_kept, s_sound_kept;
static int s_halfway, s_clock_held, s_sound_held;
static int s_wheels_halfway; /* the last step had a halfway picture, so the wheels take their step in two halves */
#define SMOKE_FIRST_WORD 11u /* words of a smoke record that move; the words before belong to the game's lists */
#define SMOKE_END_WORD 45u
static uint32_t s_smoke, s_smoke_kept[SMOKE_END_WORD], s_smoke_random = 1;
static atomic_ullong s_pictures, s_betweens, s_cuts, s_blends;

static uint32_t rd(uint32_t a) { return psx_mod_read_word(a); }
static void wr(uint32_t a, uint32_t v) { psx_mod_write_word(a, v); }
static int racing(void) { return psx_mod_read_byte(MODE) == 1u && psx_mod_read_byte(WARM_UP) == 0u; }
int rr3d_smooth_active(void) { return s_on && racing(); }

static void fast(int on) {
    psx_mod_set_guest_cycle_scale_gate(on);
    psx_mod_set_gpu_time_scale(on ? FAST_GPU_SCALE : 1u);
}

/* ---- the halfway picture ---- */

static void put(uint32_t a, uint32_t v) {
    const uint32_t real = rd(a);
    if (real == v || s_undos >= UNDO_MAX) return;
    s_undo[s_undos][0] = a;
    s_undo[s_undos++][1] = real;
    wr(a, v);
}
static void put_back(void) {
    while (s_undos) { s_undos--; wr(s_undo[s_undos][0], s_undo[s_undos][1]); }
    s_halfway = 0;
}
static void words(uint32_t a, uint32_t n, int32_t* before, int32_t* now) {
    memcpy(before, s_before + (a - OBJECTS_LO), n * 4u);
    for (uint32_t i = 0; i < n; i++) now[i] = (int32_t)rd(a + i * 4u);
}
static void half_points(uint32_t a, uint32_t n) {
    for (; n; n--, a += 12u) {
        int32_t before[3], now[3];
        words(a, 3, before, now);
        if (!rr3d_near(before, now)) continue;
        for (uint32_t i = 0; i < 3; i++) put(a + i * 4u, (uint32_t)rr3d_half(before[i], now[i]));
    }
}
int32_t rr3d_shown_word(uint32_t a) {
    int32_t before, now;
    if (!s_halfway) return (int32_t)rd(a);
    words(a, 1, &before, &now);
    return rr3d_half(before, now);
}
/* 1 = halfway, 0 = did not move, -1 = a cut */
static int half_object(uint32_t o) {
    int32_t before[3], now[3], rows_before[5], rows_now[5];
    int16_t from[10], to[10], half[10];
    words(o + POSITION, 3, before, now);
    if (!rr3d_near(before, now)) return -1;
    words(o + ROTATION, 5, rows_before, rows_now);
    memcpy(from, rows_before, sizeof from);
    memcpy(to, rows_now, sizeof to);
    memcpy(half, to, sizeof half); /* the tenth half-word is not part of the rotation */
    const int turned = rr3d_half_rotation(from, to, half);
    if (turned < 0) return -1;
    if (!turned && !memcmp(before, now, sizeof now)) return 0;
    half_points(o + POSITION, 1);
    if (turned) {
        memcpy(rows_now, half, sizeof half);
        for (uint32_t i = 0; i < 5; i++) put(o + ROTATION + i * 4u, (uint32_t)rows_now[i]);
    }
    return 1;
}

/* 0x800A0254, read the pads: the first call of a turn. A press in a turn without a step would be lost. */
static int pads(struct CPUState* cpu, uint32_t a) {
    (void)a;
    s_between = s_stepped && racing() && (cpu->gpr[31] & 0x1FFFFFu) == RACE_PAD_RETURN;
    s_stepped = 0;
    if (!racing()) put_back(); /* the race was left */
    if (s_between) s_betweens++;
    return s_between;
}
/* 0x8009FB7C, the clock tick of a turn. The turn between gets no time; the next real turn gets it. */
static void tick(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    const int race = racing();
    fast(race && s_on);
    if (race) s_pictures++;
    if (s_between) { s_time_kept = rd(LAST_TIME); wr(LAST_TIME, rd(TIME)); }
}
/* 0x8001F0C0, after the tick */
static void after_tick(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    if (s_between) wr(LAST_TIME, s_time_kept);
}

/* 0x8001F140, the race step */
static void before_step(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    put_back();
    rr3d_riders_drawn();
    s_on = s_want;
    s_stepped = s_on && !s_between && racing() && rd(ELAPSED) != 0u;
    if (s_stepped) memcpy(s_before, memory_get_ram_ptr() + (OBJECTS_LO & 0x1FFFFFu), sizeof s_before);
}
/* 0x80022464, the first call that prepares a picture */
static void prepare(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    int32_t before, now;
    if (!s_between) s_wheels_halfway = 0;
    if (!s_stepped || !racing()) { s_stepped = 0; return; }
    words(CAMERA + CAMERA_VIEW, 1, &before, &now);
    if (before != now || half_object(CAMERA) < 0) { s_cuts++; return; } /* another view: show it at once */
    for (size_t k = 0; k < sizeof POOL / sizeof POOL[0]; k++)
        for (uint32_t i = 0; i < POOL[k].count; i++) {
            const uint32_t o = POOL[k].base + i * POOL[k].stride;
            if (half_object(o) <= 0) continue;
            s_blends++;
            half_points(o + CORNERS, 8);
            if (POOL[k].base == BIKES) { half_points(o + BIKE_POINT_A, 1); half_points(o + BIKE_POINT_B, 1); }
        }
    words(CAMERA + CAMERA_HEADING, 1, &before, &now);
    put(CAMERA + CAMERA_HEADING, ((uint32_t)now & 0xFFFF0000u) | rr3d_half_heading((uint32_t)before, (uint32_t)now));
    s_halfway = s_wheels_halfway = 1;
}
/* 0x80091B98 to 0x80023AEC, the poses of the riders: they follow the race clock */
static void poses(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    if (s_halfway) {
        s_clock_kept = rd(RACE_CLOCK);
        s_clock_held = 1;
        wr(RACE_CLOCK, s_clock_kept - rd(ELAPSED) / 2u);
    }
    rr3d_riders_picture();
}
/* First call after rider poses, before the next use of race time. */
static void poses_end(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    if (s_clock_held) wr(RACE_CLOCK, s_clock_kept);
    s_clock_held = 0;
}

/* ---- things that step once a picture ---- */

static void smoke_back(void) {
    if (s_smoke) for (uint32_t i = SMOKE_FIRST_WORD; i < SMOKE_END_WORD; i++) wr(s_smoke + i * 4u, s_smoke_kept[i]);
    s_smoke = 0;
}
/* 0x800332B0, one puff: $a1 = its record */
static void smoke(struct CPUState* cpu, uint32_t a) {
    (void)a;
    smoke_back();
    if (!s_between) return;
    s_smoke = cpu->gpr[5];
    for (uint32_t i = SMOKE_FIRST_WORD; i < SMOKE_END_WORD; i++) s_smoke_kept[i] = rd(s_smoke + i * 4u);
}
/* 0x800A6368, a random number. The race uses the same row of numbers, so smoke that holds still takes its own. */
static int random_number(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (!s_between || cpu->gpr[31] != SMOKE_RANDOM_RETURN) return 0;
    s_smoke_random = s_smoke_random * 1103515245u + 12345u;
    cpu->gpr[2] = s_smoke_random >> 16 & 0x7FFFu;
    return 1;
}
/* 0x800234CC, a wheel: takes 44 * (speed / 4) off the angle in the top 15 bits. Two turns draw one step: first the
 * halfway picture (in the turn between), then the picture of the step. Add half of it back in each of them; it is an
 * even number. Without a halfway picture the wheel waits for the second one. */
static void wheel(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const uint32_t w = cpu->gpr[4];
    if (!(s_between || s_wheels_halfway) || psx_mod_read_half(rd(w) + 24u) != WHEEL_TYPE) return;
    const int32_t step = 44 * ((int32_t)rd(w + 504u) >> 2);
    wr(w + 40u, rd(w + 40u) + ((uint32_t)(s_wheels_halfway ? step / 2 : step) << 17));
}
/* 0x8001C0CC, the HUD: the 3D scene is drawn */
static void hud(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    smoke_back();
    put_back();
    rr3d_riders_drawn();
    if (s_between) wr(HUD_COUNT, rd(HUD_COUNT) - 1u);
}
/* 0x8001D3A0, HUD parts that slide in and out; $a1 = a new request */
static int slide(struct CPUState* cpu, uint32_t a) { (void)a; return s_between && !cpu->gpr[5]; }
/* Before the per-picture sound check, keep the extra turn off the eighth count. */
static void sound(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    if (!s_between) return;
    s_sound_kept = rd(SOUND_COUNT);
    s_sound_held = 1;
    wr(SOUND_COUNT, 1u);
}
/* Back in the race frame after the sound check. */
static void sound_end(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    if (s_sound_held) wr(SOUND_COUNT, s_sound_kept);
    s_sound_held = 0;
}

/* ---- speed, option, savestates ---- */

/* 0x8009F978 to 0x80021E9C, the wait for the swap: it spins, so a fast CPU would only cost the host time. */
static void wait_begin(struct CPUState* cpu, uint32_t a) { (void)cpu; (void)a; psx_mod_set_guest_cycle_scale_gate(0); }
/* Swap complete, resume race work. */
static void wait_end(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    psx_mod_set_guest_cycle_scale_gate(s_on && racing());
}
/* A finished race is left without another turn of its loop, so no tick clears the speed for the menus (the results page
 * was skipped then). Whatever the option says: it may have gone off in the last step. */
static void refresh(void) { if (!racing()) fast(0); }

/* Backups belong to pre-load RAM. (A state saved while a halfway picture is prepared holds
 * the halfway places: at most one refresh behind.) */
static void forget(void) {
    s_undos = 0; s_smoke = 0;
    s_stepped = s_between = s_halfway = s_wheels_halfway = s_clock_held = s_sound_held = 0;
    rr3d_riders_forget();
}
/* A successful load restores the CPU gate (possibly mid-swap), but not the GPU scale. */
static void loaded(void) {
    forget();
    if (s_on && racing()) psx_mod_set_gpu_time_scale(FAST_GPU_SCALE);
    else fast(0);
}
static void choose(void) {
    s_want = psx_mod_option_bool(!psx_mod_option_is("frame_rate", "original"), "RR3D_60FPS");
}
static void activate(void) {
    forget();
    choose();
    s_on = s_want;
    fprintf(stdout, "rr3d: smooth motion %s (rr3d.enhancement.smooth-motion 1.0)\n", s_on ? "60 fps" : "original");
    fflush(stdout);
}
static int option_changed(const char* option_id, const char* value) {
    (void)option_id; (void)value;
    choose();
    return 1;
}
static int command(const char* args, char* reply, int cap) {
    if (args && !strcmp(args, "on")) s_want = 1;
    if (args && !strcmp(args, "off")) s_want = 0;
    if (!reply || cap <= 0) return 0;
    int n = snprintf(reply, (size_t)cap, "{\"on\":%d,\"pictures\":%llu,\"between\":%llu,\"cuts\":%llu,\"blends\":%llu,\"fades\":%llu}",
                    s_on, s_pictures, s_betweens, s_cuts, s_blends, rr3d_riders_fades());
    return n < cap ? n : cap - 1;
}

PSX_MOD_CONSTRUCTOR(rr3d_register_smooth) {
    rr3d_riders_register(ID);
    (void)psx_mod_register_command("rr3d_smooth", command);
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_option_changed_plugin(ID, option_changed);
    (void)psx_mod_register_savestate_plugin(ID, loaded);
    (void)psx_mod_register_vblank_plugin(ID, refresh);
    (void)psx_mod_register_function_filter_plugin(ID, 0x800A0254u, pads);
    (void)psx_mod_register_function_entry_plugin(ID, 0x8009FB7Cu, tick);
    (void)psx_mod_register_function_entry_plugin(ID, 0x8001F0C0u, after_tick);
    (void)psx_mod_register_function_entry_plugin(ID, 0x8001F140u, before_step);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80022464u, prepare);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80091B98u, poses);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80023AECu, poses_end);
    (void)psx_mod_register_function_entry_plugin(ID, 0x800332B0u, smoke);
    (void)psx_mod_register_function_filter_plugin(ID, 0x800A6368u, random_number);
    (void)psx_mod_register_function_entry_plugin(ID, 0x800234CCu, wheel);
    (void)psx_mod_register_function_entry_plugin(ID, 0x8001C0CCu, hud);
    (void)psx_mod_register_function_filter_plugin(ID, 0x8001D3A0u, slide);
    (void)psx_mod_register_function_entry_plugin(ID, 0x8001672Cu, sound);
    (void)psx_mod_register_function_entry_plugin(ID, 0x8001EF78u, sound_end);
    (void)psx_mod_register_function_entry_plugin(ID, 0x8009F978u, wait_begin);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80021E9Cu, wait_end);
}
