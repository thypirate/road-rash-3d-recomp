/* A synthetic race drives the registered hooks on 2 MB of RAM. Keep addresses and limits independent
 * of the plugin so an incorrect constant can fail a check. No disc data is used.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_smooth_test.c src/rr3d_smooth.c -o build-win/rr3d_smooth_test.exe */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "rr3d_blend.h"
#include "rr3d_smooth.h"

#define MODE 0x8010F640u
#define TIME 0x8010F644u
#define CLOCK 0x8010F648u
#define ELAPSED 0x8010F64Cu
#define LAST_TIME 0x800C20C8u
#define HUD_COUNT 0x800C19C0u
#define SOUND_COUNT 0x800C235Cu
#define BIKE 0x800C5F28u
#define CAR 0x800D3CD4u /* the last place of the last pool */
#define CAMERA 0x800D7F40u
#define POSITION 0x1C0u
#define ROTATION 0x1CCu
#define VIEW (CAMERA + 0x318u)
#define HEADING (CAMERA + 0x304u)
#define SMOKE 0x80150000u
#define WHEEL 0x80151000u
#define WHEEL_KIND 0x80152000u

static uint8_t g_ram[0x200000];
static int g_checks, g_failures;
#define CHECK(ok, name)                                                                                                \
    do {                                                                                                               \
        g_checks++;                                                                                                    \
        if (!(ok)) {                                                                                                   \
            g_failures++;                                                                                              \
            printf("FAIL line %d: %s\n", __LINE__, name);                                                              \
        }                                                                                                              \
    } while (0)

uint8_t* memory_get_ram_ptr(void) { return g_ram; }
static uint32_t rd(uint32_t a) {
    uint32_t v;
    memcpy(&v, g_ram + (a & 0x1FFFFFu), 4);
    return v;
}
static void wr(uint32_t a, uint32_t v) { memcpy(g_ram + (a & 0x1FFFFFu), &v, 4); }

/* ---- stand-ins for the framework ---- */
static struct {
    uint32_t a;
    PSXModFunctionEntryCallback entry;
    PSXModFunctionFilterCallback filter;
} g_hook[32];
static int g_hooks, g_gate, g_original;
static uint32_t g_gpu = 1;
static PSXModActivationCallback g_activate, g_loaded;
static PSXModVBlankCallback g_refresh;
static PSXModOptionChangedCallback g_changed;
static PSXModCommandFn g_command;
int psx_mod_register_activation_plugin(const char* id, PSXModActivationCallback f) {
    (void)id;
    g_activate = f;
    return 1;
}
int psx_mod_register_savestate_plugin(const char* id, PSXModActivationCallback f) {
    (void)id;
    g_loaded = f;
    return 1;
}
int psx_mod_register_vblank_plugin(const char* id, PSXModVBlankCallback f) {
    (void)id;
    g_refresh = f;
    return 1;
}
int psx_mod_register_option_changed_plugin(const char* id, PSXModOptionChangedCallback f) {
    (void)id;
    g_changed = f;
    return 1;
}
int psx_mod_register_command(const char* name, PSXModCommandFn f) {
    (void)name;
    g_command = f;
    return 1;
}
int psx_mod_register_function_entry_plugin(const char* id, uint32_t a, PSXModFunctionEntryCallback f) {
    (void)id;
    g_hook[g_hooks].a = a;
    g_hook[g_hooks++].entry = f;
    return 1;
}
int psx_mod_register_function_filter_plugin(const char* id, uint32_t a, PSXModFunctionFilterCallback f) {
    (void)id;
    g_hook[g_hooks].a = a;
    g_hook[g_hooks++].filter = f;
    return 1;
}
/* src/rr3d_riders.c has its own test. Here: 1 = the riders are worked out and not put back yet. */
static int g_rider_poses, g_riders_forgotten;
static int32_t g_lean;
void rr3d_riders_register(const char* id) { CHECK(!strcmp(id, "rr3d.smooth"), "one plugin"); }
void rr3d_riders_forget(void) { g_rider_poses = -1; g_riders_forgotten++; }
void rr3d_riders_picture(void) {
    g_rider_poses = 1;
    g_lean = rr3d_shown_word(BIKE + 684u);
}
void rr3d_riders_drawn(void) { g_rider_poses = 0; }
unsigned long long rr3d_riders_fades(void) { return 0; }
void psx_mod_set_guest_cycle_scale_gate(int on) { g_gate = on != 0; }
void psx_mod_set_gpu_time_scale(uint32_t n) { g_gpu = n; }
uint32_t psx_mod_read_word(uint32_t a) { return rd(a); }
uint16_t psx_mod_read_half(uint32_t a) { return (uint16_t)(rd(a & ~3u) >> (a & 2u) * 8u); }
uint8_t psx_mod_read_byte(uint32_t a) { return g_ram[a & 0x1FFFFFu]; }
void psx_mod_write_word(uint32_t a, uint32_t v) { wr(a, v); }
int psx_mod_option_is(const char* id, const char* v) {
    return !strcmp(id, "frame_rate") && !strcmp(v, g_original ? "original" : "smooth");
}
int psx_mod_option_bool(int choice, const char* env) {
    CHECK(!strcmp(env, "RR3D_60FPS"), "name of the variable");
    return choice;
}

static CPUState g_cpu;
/* 1 = the plugin skips the call */
static int call(uint32_t a, uint32_t ra, uint32_t a0, uint32_t a1) {
    int skip = 0, found = 0;
    g_cpu.gpr[31] = ra;
    g_cpu.gpr[4] = a0;
    g_cpu.gpr[5] = a1;
    for (int i = 0; i < g_hooks; i++) {
        if (g_hook[i].a != a) continue;
        found = 1;
        if (g_hook[i].entry)
            g_hook[i].entry(&g_cpu, a);
        else
            skip |= g_hook[i].filter(&g_cpu, a);
    }
    CHECK(found, "expected hook missing");
    return skip;
}

/* ---- the made-up race ---- */
static int g_pad_reads, g_slides, g_sounds, g_swap_gate, g_draw_gate, g_all, g_jump, g_view, g_finish;
static uint32_t g_random, g_pose_clock, g_refreshes;
static int32_t g_shown_bike, g_shown_car, g_shown_camera, g_ready_bike, g_ready_car;
static int32_t g_hud_bike;
static const int16_t* g_turn;
static uint32_t g_shown_heading;

static void move(uint32_t o, int32_t by) {
    for (uint32_t i = 0; i < 3; i++)
        wr(o + POSITION + i * 4u, rd(o + POSITION + i * 4u) + (uint32_t)by);
}
/* One axis, 40 and 62 degrees: all nine numbers differ. The tenth half-word is something else. */
static const int16_t TURNED[2][10] = {
    {3206, -1974, 1613, 2248, 3412, -293, -1202, 1114, 3754, 77},
    {2078, -2589, 2399, 3210, 2544, -35, -1467, 1898, 3320, 77},
};
static void turn_to(uint32_t o, const int16_t* rotation) { memcpy(g_ram + ((o + ROTATION) & 0x1FFFFFu), rotation, 20); }
static void step(void) {
    const int32_t t = (int32_t)rd(ELAPSED);
    CHECK(!g_rider_poses, "the race sees the poses of the game");
    if (!t) return;
    wr(BIKE + 684u, rd(CLOCK) * 100u + 1000u);
    wr(CLOCK, rd(CLOCK) + (uint32_t)t);
    if (g_all) { /* every word that a halfway picture can change */
        static const uint32_t P[7][3] = {{BIKE, 0x4AC, 18},        {0x800CB348u, 0x26C, 18}, {0x800CDEF8u, 0x214, 16},
                                         {0x800D0048u, 0x264, 14}, {0x800D21D8u, 0x24C, 4},  {0x800D2B18u, 0x200, 6},
                                         {0x800D3728u, 0x1E4, 4}};
        const int16_t* turned = TURNED[rd(CLOCK) / 10u & 1u];
        turn_to(CAMERA, turned);
        for (int k = 0; k < 7; k++)
            for (uint32_t i = 0; i < P[k][2]; i++) {
                const uint32_t o = P[k][0] + i * P[k][1];
                turn_to(o, turned);
                for (uint32_t c = 0; c < 9; c++)
                    move(c < 8 ? o + 0x160u + c * 12u - POSITION : o, 1000 * t);
                if (!k) {
                    move(o + 0x218u - POSITION, 1000 * t);
                    move(o + 0x370u - POSITION, 1000 * t);
                }
            }
    } else {
        move(BIKE, 1000 * t);
        move(CAR, -500 * t);
    }
    move(CAMERA, 1000 * t);
    if (g_turn) {
        turn_to(BIKE, g_turn);
        g_turn = NULL;
    }
    if (g_view) {
        wr(VIEW, rd(VIEW) + 1u);
        g_view = 0;
    }
    if (g_jump) {
        move(BIKE, 500 << 10);
        g_jump = 0;
    }
    wr(HEADING, (rd(HEADING) & 0xFFFF0000u) | ((rd(HEADING) + 4u * (uint32_t)t) & 4095u));
    if (g_finish) g_ram[MODE & 0x1FFFFFu] = 2;
}
static void draw(void) {
    g_shown_bike = g_ready_bike;
    g_shown_car = g_ready_car;
    g_shown_camera = (int32_t)rd(CAMERA + POSITION);
    g_shown_heading = rd(HEADING); /* read live */
    g_draw_gate = g_gate;
    (void)call(0x800234CCu, 0, WHEEL, 0);
    wr(WHEEL + 40u, rd(WHEEL + 40u) - (44u * (uint32_t)((int32_t)rd(WHEEL + 504u) >> 2) << 17));
    (void)call(0x800332B0u, 0, 0, SMOKE);
    for (uint32_t i = 11; i < 45; i++)
        wr(SMOKE + i * 4u, rd(SMOKE + i * 4u) + i);
    if (!call(0x800A6368u, 0x80033508u, 0, 0)) g_random = g_random * 5u + 1u;
    CHECK(g_rider_poses || rd(CLOCK) == 0, "smooth poses until the scene is drawn");
    (void)call(0x8001C0CCu, 0, 0, 0);
    CHECK(!g_rider_poses, "then those of the game");
    g_hud_bike = (int32_t)rd(BIKE + POSITION);
    wr(HUD_COUNT, rd(HUD_COUNT) + 1u);
    if (!call(0x8001D3A0u, 0, 0, 0)) g_slides++;
    (void)call(0x8001672Cu, 0, 0, 0);
    {
        const uint32_t n = rd(SOUND_COUNT);
        if (!(n & 7u)) g_sounds++;
        wr(SOUND_COUNT, n + 1u);
    }
    (void)call(0x8001EF78u, 0, 0, 0);
}
static void turn(uint32_t refreshes) {
    if (!call(0x800A0254u, 0x8001F784u, 0, 0)) g_pad_reads++;
    (void)call(0x8009FB7Cu, 0, 0, 0);
    wr(ELAPSED, rd(TIME) - rd(LAST_TIME));
    wr(LAST_TIME, rd(TIME));
    (void)call(0x8001F0C0u, 0, 0, 0);
    draw();
    (void)call(0x8001F140u, 0, 0, 0);
    step();
    if (g_ram[MODE & 0x1FFFFFu] == 1) {
        (void)call(0x80022464u, 0, 0, 0);
        g_ready_bike = (int32_t)rd(BIKE + POSITION);
        g_ready_car = (int32_t)rd(CAR + POSITION);
        (void)call(0x80091B98u, 0, 0, 0);
        g_pose_clock = rd(CLOCK);
        (void)call(0x80023AECu, 0, 0, 0);
        (void)call(0x8009F978u, 0, 0, 0);
        g_swap_gate = g_gate;
    }
    for (; refreshes; refreshes--) {
        wr(TIME, rd(TIME) + 5u);
        g_refreshes++;
        g_refresh();
    }
    if (g_ram[MODE & 0x1FFFFFu] == 1) (void)call(0x80021E9Cu, 0, 0, 0);
}
static void begin(int original) {
    memset(g_ram, 0, sizeof g_ram);
    g_original = original;
    g_all = g_jump = g_view = g_finish = 0;
    g_pad_reads = g_slides = g_sounds = 0;
    g_random = 7;
    g_refreshes = 0;
    g_gate = 0;
    g_gpu = 1;
    g_ram[MODE & 0x1FFFFFu] = 1;
    wr(TIME, 1000);
    wr(LAST_TIME, 990);
    const uint32_t all[3] = {BIKE, CAR, CAMERA};
    static const int16_t unit[10] = {4096, 0, 0, 0, 4096, 0, 0, 0, 4096, 77};
    for (int i = 0; i < 3; i++)
        turn_to(all[i], unit);
    wr(HEADING, 0xABCD0000u | 4080u);
    wr(VIEW, 2);
    wr(SOUND_COUNT, 1);
    wr(WHEEL, WHEEL_KIND);
    wr(WHEEL_KIND + 24u, 5);
    wr(WHEEL + 504u, 4000);
    g_activate();
}
/* What the race itself has: must not depend on the extra pictures. */
static uint32_t race_sum(void) {
    uint32_t h = 2166136261u;
    for (uint32_t a = BIKE; a < 0x800D8400u; a += 4)
        h = (h ^ rd(a)) * 16777619u;
    return ((h ^ rd(CLOCK)) * 16777619u) ^ g_random;
}

static void maths(void) {
    CHECK(rr3d_half(-10, 11) == 0 && rr3d_half(INT32_MIN, INT32_MAX) == -1, "midpoint rounds toward start");
    CHECK(rr3d_half_heading(4090, 10) == 2, "heading over the zero point");
    CHECK(rr3d_half_heading(10, 4090) == 2, "heading over the zero point, back");
    CHECK(rr3d_half_heading(100, 200) == 150, "heading");
    const int16_t a[9] = {4096, 0, 0, 0, 4096, 0, 0, 0, 4096}, b[9] = {3547, 2048, 0, -2048, 3547, 0, 0, 0, 4096};
    const int16_t c[9] = {0, 4096, 0, -4096, 0, 0, 0, 0, 4096};
    int16_t h[9];
    CHECK(rr3d_half_rotation(a, a, h) == 0, "no turn");
    CHECK(rr3d_half_rotation(a, b, h) == 1, "30 degrees is a turn");
    CHECK(abs(h[0] - 3956) < 3 && abs(h[1] - 1060) < 3 && h[8] == 4096, "half of 30 degrees is 15");
    CHECK(rr3d_half_rotation(a, c, h) == -1, "90 degrees is a cut");
    const int32_t p[3] = {0, 0, 0}, q[3] = {(400 << 10), 0, 0}, r[3] = {0, (400 << 10) + 1, 0};
    CHECK(rr3d_near(p, q) && !rr3d_near(p, r), "400 units included, next unit excluded");
}
static void same_race(void) {
    uint32_t sum[2], hud[2], wheel[2], smoke[2];
    int pads[2], slides[2], sounds[2];
    for (int smooth = 0; smooth < 2; smooth++) {
        begin(!smooth);
        for (int i = 0; i < 40; i++) {
            if (smooth) {
                turn(1);
                turn(1);
            } else
                turn(2);
        }
        (void)call(0x8001C0CCu, 0, 0, 0); /* the next HUD call gives the real values back */
        sum[smooth] = race_sum();
        hud[smooth] = rd(HUD_COUNT);
        wheel[smooth] = rd(WHEEL + 40u);
        smoke[smooth] = rd(SMOKE + 80u);
        pads[smooth] = g_pad_reads;
        slides[smooth] = g_slides;
        sounds[smooth] = g_sounds;
        CHECK(g_refreshes == 80, "same time");
        CHECK(g_draw_gate == smooth && g_swap_gate == 0 && g_gpu == (smooth ? 64u : 1u),
              "fast only when smooth, not in the wait");
    }
    CHECK(sum[0] == sum[1], "the race is the same");
    CHECK(wheel[0] - wheel[1] == 22000u << 17, "wheels: the last picture is halfway, half a step ahead");
    CHECK(smoke[0] == smoke[1], "smoke");
    CHECK(pads[0] == pads[1] && slides[0] == slides[1], "pads and slides");
    CHECK(sounds[0] == sounds[1], "sound check");
    CHECK(hud[0] - hud[1] <= 1u, "HUD counter"); /* the extra call above */
}
static void pictures(void) {
    begin(0);
    turn(1); /* steps by 10 ticks and prepares halfway */
    const int32_t camera = (int32_t)rd(CAMERA + POSITION);
    CHECK(g_ready_bike == 5000 && g_ready_car == -2500 && camera == 5000, "halfway in the prepared picture");
    CHECK(g_lean == 500, "the lean halfway");
    CHECK(g_pose_clock == 5 && rd(CLOCK) == 10, "poses halfway, race clock real");
    turn(1); /* between: draws the halfway picture, prepares the real one */
    CHECK(g_shown_bike == 5000 && g_shown_car == -2500 && g_shown_camera == 5000, "halfway picture shown");
    CHECK(g_lean == 1000, "the lean as it is");
    CHECK(g_hud_bike == 10000, "the HUD sees the real places");
    CHECK(g_shown_heading == (0xABCD0000u | 4u), "camera heading halfway, upper half kept");
    CHECK(g_ready_bike == 10000 && rd(BIKE + POSITION) == 10000 && rd(CLOCK) == 10 && g_pose_clock == 10,
          "real picture prepared, no step");
    turn(1);
    CHECK(g_shown_bike == 10000 && g_ready_bike == 15000, "real picture shown, next one halfway");
    CHECK(rd(CLOCK) == 20, "the next step gets the time of both turns");
    int32_t last = g_shown_bike;
    for (int i = 0; i < 30; i++) {
        const uint32_t wheel = rd(WHEEL + 40u);
        turn(1);
        CHECK(wheel - rd(WHEEL + 40u) == 22000u << 17, "wheels turn by half a step in every picture");
        CHECK(g_shown_bike - last == 5000, "every picture moves by the same way");
        last = g_shown_bike;
    }
}
static void first_pair(void) {
    begin(0);
    turn(1);
    turn(1);
}
static void cuts(void) {
    first_pair();
    g_view = 1;
    turn(1);
    CHECK(g_ready_bike == 20000 && g_ready_car == -10000, "another view: everything is shown at once");
    const uint32_t wheel = rd(WHEEL + 40u);
    turn(1);
    CHECK(rd(WHEEL + 40u) == wheel, "no halfway picture: the wheel waits");
    turn(1);
    CHECK(wheel - rd(WHEEL + 40u) == 44000u << 17, "and takes its whole step");
    first_pair();
    g_jump = 1;
    turn(1);
    CHECK(g_ready_bike == 20000 + (500 << 10), "a jump is shown at once");
    CHECK(g_ready_car == -7500, "the others stay halfway");
    first_pair();
    g_jump = 1;
    g_turn = TURNED[0];
    turn_to(BIKE, TURNED[1]);
    turn(1);
    CHECK(!memcmp(g_ram + ((BIKE + ROTATION) & 0x1FFFFFu), TURNED[0], 20),
          "a jump keeps the rotation of the new place");
    static const int16_t fallen[10] = {0, 4096, 0, -4096, 0, 0, 0, 0, 4096, 77};
    first_pair();
    g_turn = fallen;
    turn(1);
    CHECK(!memcmp(g_ram + ((BIKE + ROTATION) & 0x1FFFFFu), fallen, 20), "a fall is shown at once");
    CHECK(rd(BIKE + POSITION) == 20000, "with its real place");
}
static void everything_moves(void) {
    begin(1);
    g_all = 1;
    turn(2);
    turn(2);
    turn(2);
    const uint32_t real = race_sum();
    begin(0);
    g_all = 1;
    for (int i = 0; i < 5; i++)
        turn(1);
    CHECK(race_sum() != real, "halfway values are in RAM while a picture is prepared");
    CHECK((int32_t)rd(0x800D3728u + 3u * 0x1E4u + 0x160u + 92u) == 25000,
          "the last corner of the last object is halfway too");
    CHECK(rd(BIKE + 17u * 0x4ACu + 0x218u + 8u) == 25000 && rd(BIKE + 17u * 0x4ACu + 0x370u + 8u) == 25000,
          "both points of the last bike");
    CHECK((rd(HEADING) & 4095u) == ((4080u + 100u) & 4095u), "camera heading: the last word that is kept");
    CHECK((rd(CAMERA + ROTATION + 16u) >> 16) == 77, "the half-word behind the rotation stays");
    turn(1);
    CHECK(race_sum() == real, "every word goes back");
}
static void option_live(void) {
    begin(0);
    turn(1);
    g_original = 1;
    CHECK(g_changed("frame_rate", "original") == 1, "live option change rejected");
    turn(1);
    turn(2);
    turn(2);
    CHECK(g_gate == 0 && g_gpu == 1, "off: PS1 speed");
    CHECK(g_ready_bike == (int32_t)rd(BIKE + POSITION) && g_ready_bike == 1000 * (int32_t)rd(CLOCK),
          "off: real positions");
    g_original = 0;
    (void)g_changed("frame_rate", "smooth");
    turn(1);
    turn(1);
    turn(1);
    CHECK(g_gate == 1 && g_gpu == 64, "on again");
    turn(1);
    const int32_t a = g_shown_bike;
    turn(1);
    const int32_t b = g_shown_bike;
    turn(1);
    CHECK(b - a == 5000 && g_shown_bike - b == 5000, "on again: every picture moves");
}
static void load_and_leave(void) {
    static uint8_t kept[sizeof g_ram];
    begin(0);
    memcpy(kept, g_ram, sizeof g_ram);
    turn(1);
    turn(1);
    turn(1);
    memcpy(g_ram, kept, sizeof g_ram);
    const int forgotten = g_riders_forgotten;
    g_loaded();
    CHECK(g_riders_forgotten == forgotten + 1, "a load: the riders start anew");
    (void)call(0x8001C0CCu, 0, 0, 0);
    (void)call(0x80023AECu, 0, 0, 0);
    (void)call(0x8001EF78u, 0, 0, 0);
    CHECK(!memcmp(g_ram, kept, sizeof g_ram), "nothing of the old race is written into a loaded state");
    begin(0);
    turn(1);
    (void)call(0x8001F140u, 0, 0, 0); /* a load in the middle of the poses and of the sound call */
    wr(ELAPSED, 10);
    step();
    (void)call(0x80022464u, 0, 0, 0);
    (void)call(0x80091B98u, 0, 0, 0);
    memcpy(g_ram, kept, sizeof g_ram);
    g_loaded();
    (void)call(0x80023AECu, 0, 0, 0);
    CHECK(!memcmp(g_ram, kept, sizeof g_ram), "race clock of a loaded state");
    begin(0);
    turn(1);
    CHECK(call(0x800A0254u, 0x8001F784u, 0, 0) == 1, "between");
    (void)call(0x8001672Cu, 0, 0, 0);
    memcpy(g_ram, kept, sizeof g_ram);
    g_loaded();
    (void)call(0x8001EF78u, 0, 0, 0);
    CHECK(!memcmp(g_ram, kept, sizeof g_ram), "sound counter of a loaded state");
    begin(0);
    turn(1);
    CHECK(call(0x800A0254u, 0x80012344u, 0, 0) == 0, "another reader of the pads is never skipped");
    first_pair();
    g_finish = 1;
    turn(1);
    CHECK(g_gate == 0 && g_gpu == 1, "after a finish the menus run at PS1 speed");
    CHECK(rd(BIKE + POSITION) == 20000, "and the last places are real");
    CHECK(call(0x800A0254u, 0x80012344u, 0, 0) == 0, "menus read the pads");
}
static void transitions(void) {
    first_pair();
    g_original = 1;
    g_changed("frame_rate", "original");
    g_finish = 1;
    turn(1);
    CHECK(!g_gate && g_gpu == 1, "switching off on the finish step leaves menus at normal speed");

    begin(0);
    turn(1);
    wr(MODE, 3);
    g_loaded();
    CHECK(!g_gate && g_gpu == 1, "a loaded pause screen starts at normal speed");
    wr(MODE, 1);
    g_loaded();
    CHECK(!g_gate && g_gpu == 64, "loading a race during swap keeps the saved gate closed");
    call(0x80021E9Cu, 0, 0, 0);
    CHECK(g_gate, "swap end opens the gate after load");
    begin(1);
    g_gate = 1;
    g_loaded();
    CHECK(!g_gate && g_gpu == 1, "original mode closes a saved fast gate");

    begin(0);
    turn(1);
    call(0x800A0254u, 0x8001F784u, 0, 0);
    call(0x8009FB7Cu, 0, 0, 0);
    call(0x800332B0u, 0, 0, SMOKE);
    wr(SMOKE + 44, 99);
    wr(LAST_TIME, 123);
    g_loaded();
    call(0x8001F0C0u, 0, 0, 0);
    call(0x800332B0u, 0, 0, SMOKE + 256);
    CHECK(rd(SMOKE + 44) == 99 && rd(LAST_TIME) == 123, "load discards old smoke and tick backups");
}

static void late_pause(void) {
    begin(0);
    turn(1);
    CHECK(call(0x800A0254u, 0x8001F784u, 0, 0), "skip pads on the extra turn");
    call(0x8009FB7Cu, 0, 0, 0);
    wr(MODE, 3);
    g_refresh();
    call(0x8001F0C0u, 0, 0, 0);
    CHECK(rd(LAST_TIME) == 1000, "late pause still completes the tick");
    CHECK(!call(0x800A0254u, 0x80012344u, 0, 0), "pause menu reads pads");
    CHECK(rd(BIKE + POSITION) == 10000 && !g_gate && g_gpu == 1, "pause before HUD restores on menu pads");
}

static void timing(void) {
    begin(0);
    wr(CLOCK, (uint32_t)-30);
    turn(2);
    turn(3);
    turn(1);
    CHECK(rd(ELAPSED) == 25 && rd(CLOCK) == 5, "slow turns keep all five refreshes");
    CHECK(g_ready_bike == 22500 && g_pose_clock == (uint32_t)-7, "odd step rounds poses toward now");
    const int16_t zero[9] = {0};
    int16_t half[9];
    CHECK(rr3d_half_rotation(zero, TURNED[0], half) == -1, "zero row cuts before normalization");
    wr(ELAPSED, UINT32_MAX);
    call(0x80091B98u, 0, 0, 0);
    CHECK(rd(CLOCK) == 5u - 2147483647u, "large pose offset wraps in guest arithmetic");
    call(0x80023AECu, 0, 0, 0);
    CHECK(rd(CLOCK) == 5, "large pose offset restores the clock");
}

static void debug_reply(void) {
#ifdef TEST_DEBUG_STORAGE
    extern int debug_storage_is_atomic(void);
    CHECK(debug_storage_is_atomic(), "debug requests and counters must be atomic");
#endif
    begin(0);
    char reply[160];
    int n = g_command("off", reply, sizeof reply);
    CHECK(n > 0 && n == (int)strlen(reply) && strstr(reply, "\"on\":1"), "off waits for the step");
    turn(1);
    g_command("on", reply, sizeof reply);
    CHECK(strstr(reply, "\"on\":0"), "on waits for the step");
    turn(1);
    CHECK(g_command("", reply, 5) == 4 && !reply[4], "short reply counts only stored bytes");
    CHECK(g_command("", reply, 0) == 0, "empty buffer has no reply");
}

int main(void) {
    transitions();
    late_pause();
    timing();
    debug_reply();
    maths();
    same_race();
    pictures();
    cuts();
    everything_moves();
    option_live();
    load_and_leave();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
