/* Made-up riders and clips drive the pose hooks on 2 MB of RAM. Addresses are written here a second time, so that a wrong
 * number in the plugin fails a check. No disc data is used.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_riders_test.c src/rr3d_riders.c -o build-win/rr3d_riders_test.exe */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "rr3d_smooth.h"

#define CLOCK 0x8010F648u
#define RECORD(i) (0x800D9658u + (i) * 2392u)
#define OBJECT(i) (0x80100000u + (i) * 0x400u)
#define PARTS(i) (0x80110000u + (i) * 0x400u)
#define EVENTS(i) (0x80120000u + (i) * 0x100u)
#define CLIP 0x80130000u
#define BIKE 0x80131000u
#define KIND 0x80132000u
#define VERSIONS 0x80132100u
#define MODEL 0x80132200u

static uint8_t g_ram[0x200000];
static CPUState g_cpu;
static int g_checks, g_failures, g_active, g_halfway;
#define CHECK(ok, name)                                                                                                \
    do {                                                                                                               \
        g_checks++;                                                                                                    \
        if (!(ok)) {                                                                                                   \
            g_failures++;                                                                                              \
            printf("FAIL line %d: %s\n", __LINE__, name);                                                              \
        }                                                                                                              \
    } while (0)

static uint8_t* at(uint32_t a) { return g_ram + (a & 0x1FFFFFu); }
static uint32_t rd(uint32_t a) {
    uint32_t v;
    memcpy(&v, at(a), 4);
    return v;
}
static void wr(uint32_t a, uint32_t v) { memcpy(at(a), &v, 4); }
static void wh(uint32_t a, int v) {
    const uint16_t h = (uint16_t)v;
    memcpy(at(a), &h, 2);
}

/* ---- stand-ins ---- */
static struct {
    uint32_t a, code;
    PSXModFunctionEntryCallback f;
} g_site[8];
static int g_sites;
int psx_mod_register_instruction_plugin(const char* id, uint32_t a, uint32_t code, PSXModFunctionEntryCallback f) {
    CHECK(!strcmp(id, "test"), "name of the plugin");
    g_site[g_sites].a = a;
    g_site[g_sites].code = code;
    g_site[g_sites++].f = f;
    return 1;
}
static PSXModFunctionEntryCallback g_begin;
int psx_mod_register_function_entry_plugin(const char* id, uint32_t a, PSXModFunctionEntryCallback f) {
    CHECK(!strcmp(id, "test") && a == 0x80091928u, "one entry hook");
    g_begin = f;
    return 1;
}
static void game_pose(int i);
static int g_own_calls;
uint32_t psx_mod_call_guest_uncharged(struct CPUState* cpu, uint32_t f, uint32_t ra, uint32_t a0, uint32_t a1, uint32_t a2,
                                      uint32_t a3, uint32_t budget, int* charged) {
    (void)a1; (void)a2; (void)a3; (void)budget; (void)charged;
    CHECK(f == 0x80091928u && ra == 0x80091BE4u, "the pose routine, back to where it was called");
    const CPUState kept = *cpu;
    g_begin(cpu, f); /* the real call comes past the hook again */
    game_pose((int)((a0 - RECORD(0)) / 2392u));
    *cpu = kept;
    g_own_calls++;
    return 0;
}
void psx_mod_write_byte(uint32_t a, uint8_t v) { *at(a) = v; }
uint32_t psx_mod_read_word(uint32_t a) { return rd(a); }
uint16_t psx_mod_read_half(uint32_t a) { return (uint16_t)(at(a)[0] | at(a)[1] << 8); }
uint8_t psx_mod_read_byte(uint32_t a) { return *at(a); }
void psx_mod_write_word(uint32_t a, uint32_t v) { wr(a, v); }
int rr3d_smooth_active(void) { return g_active; }
int32_t rr3d_shown_word(uint32_t a) {
    CHECK(a == BIKE + 684u, "only the lean is asked for");
    return (int32_t)rd(a) - g_halfway;
}
static void site(uint32_t a, uint32_t code) {
    int found = 0;
    for (int i = 0; i < g_sites; i++)
        if (g_site[i].a == a) {
            CHECK(g_site[i].code == code, "instruction word");
            g_site[i].f(&g_cpu, a);
            found = 1;
        }
    CHECK(found, "hook missing");
}

/* ---- the made-up game ---- */
typedef struct { double m[9]; } Rot;
static Rot axis_turn(double x, double y, double z, double degrees) {
    const double n = sqrt(x * x + y * y + z * z), a = degrees * 0.017453292519943295, c = cos(a), s = sin(a), k = 1 - c;
    x /= n; y /= n; z /= n;
    return (Rot){{c + x * x * k, x * y * k - z * s, x * z * k + y * s, y * x * k + z * s, c + y * y * k, y * z * k - x * s,
                  z * x * k - y * s, z * y * k + x * s, c + z * z * k}};
}
static void put_part(int i, uint32_t j, Rot r) {
    for (uint32_t k = 0; k < 9; k++) wh(PARTS(i) + j * 24u + 4u + k * 2u, (int)lround(r.m[k] * 4096));
}
static Rot get_part(int i, uint32_t j) {
    Rot r;
    for (uint32_t k = 0; k < 9; k++) r.m[k] = (int16_t)psx_mod_read_half(PARTS(i) + j * 24u + 4u + k * 2u) / 4096.0;
    return r;
}
static double between(Rot a, Rot b) { /* degrees */
    double t = 0;
    for (int k = 0; k < 9; k++) t += (a.m[k] - b.m[k]) * (a.m[k] - b.m[k]);
    t = sqrt(t / 8);
    return 2 * asin(t > 1 ? 1 : t) * 57.29577951308232;
}
static Rot (*g_pose)(uint32_t part, double pose, int mirrored);
static int g_offset[3], g_offset_a_pose;
static uint32_t g_clip_parts; /* the game moves no more parts than the clip has */
static double g_shown_pose;
static int g_shown_side;
/* The pose routine of one rider: with kind 4 from one clip to the next, else from the clip. */
static void game_pose(int i) {
    const uint32_t r = RECORD(i), e = rd(r + 4) + rd(r + 12) * 12u;
    const int blends = *at(OBJECT(i) + 9u);
    if (*at(e + 1) != 4 && !blends && *at(e + 2) & 0x20u) return; /* it stands still: worked out before */
    double pose;
    int side = *at(e + 2) & 1;
    if (*at(e + 1) == 4) {
        g_cpu.gpr[18] = r;
        g_cpu.gpr[21] = (rd(r + 16) << 16) / psx_mod_read_half(e + 4);
        site(0x80090BBCu, 0x3C110001u);
        CHECK(g_cpu.gpr[18] == r, "blend: the record register stays");
        pose = g_cpu.gpr[21] / 65536.0;
        side = 0;
    } else {
        g_cpu.gpr[4] = r;
        g_cpu.gpr[22] = rd(r + 16);
        site(0x8009269Cu, 0x26D40001u);
        pose = (int32_t)g_cpu.gpr[22];
        g_cpu.gpr[22] = r;
        g_cpu.gpr[18] = 0;
        g_cpu.gpr[23] = (uint32_t)side;
        site(0x80090E78u, 0x8EC40000u);
        CHECK(g_cpu.gpr[18] < 65536u, "less than a whole pose");
        pose += g_cpu.gpr[18] / 65536.0;
        side = (int)g_cpu.gpr[23];
    }
    g_shown_pose = pose;
    g_shown_side = side;
    for (uint32_t j = 0; j < g_clip_parts; j++)
        if (rd(r + 2044u) >> j & 1u) put_part(i, j, g_pose(j, pose, side));
    for (uint32_t k = 0; k < 3; k++) wh(OBJECT(i) + 32u + k * 2u, g_offset[k] + (int)(g_offset_a_pose * pose));
    if (*at(e + 1) != 4 && !blends) *at(e + 2) |= 0x20u;
}
static void work_out(int i) {
    g_cpu.gpr[4] = RECORD(i);
    g_cpu.gpr[31] = 0x80091BE4u;
    g_begin(&g_cpu, 0x80091928u);
    CHECK(g_cpu.gpr[4] == RECORD(i) && g_cpu.gpr[31] == 0x80091BE4u, "the call goes on");
    game_pose(i);
}
static void done(int i) {
    g_cpu.gpr[16] = RECORD(i);
    site(0x80091BECu, 0x26310001u);
}
static void picture(int i) {
    rr3d_riders_picture();
    work_out(i);
    done(i);
}
static void tick(int n) { wr(CLOCK, rd(CLOCK) + (uint32_t)n); }
static void event(int i, int clip, int kind, int flags, int poses) {
    *at(EVENTS(i)) = (uint8_t)clip;
    *at(EVENTS(i) + 1) = (uint8_t)kind;
    *at(EVENTS(i) + 2) = (uint8_t)flags;
    wh(EVENTS(i) + 4u, poses);
}
static void rider(int i) {
    wr(RECORD(i), OBJECT(i));
    wr(RECORD(i) + 4u, EVENTS(i));
    wr(RECORD(i) + 24u, 10);
    wr(RECORD(i) + 40u, CLIP);
    wr(RECORD(i) + 2044u, 0x1FFFF);
    wr(OBJECT(i) + 4u, PARTS(i));
    wr(OBJECT(i) + 588u, BIKE);
    wr(OBJECT(i) + 52u, BIKE);
    wr(OBJECT(i) + 84u, KIND);
    *at(OBJECT(i) + 9u) = 1;
    for (uint32_t j = 0; j < 18; j++) {
        wr(PARTS(i) + j * 24u, 0xAAAA0000u + j);
        wh(PARTS(i) + j * 24u + 22u, 0x5A5A);
    }
    wh(OBJECT(i) + 38u, 0x1234);
    event(i, 5, 1, 0, 0);
}
static Rot slow(uint32_t part, double pose, int mirrored) { return axis_turn(1, part + 1.0, 2, (mirrored ? -2 : 2) * pose); }
static void begin(void) {
    memset(g_ram, 0, sizeof g_ram);
    memset(&g_cpu, 0, sizeof g_cpu);
    g_active = 1;
    g_halfway = 0;
    g_pose = slow;
    memset(g_offset, 0, sizeof g_offset);
    g_offset_a_pose = 0;
    g_clip_parts = 17;
    wr(KIND + 8u, VERSIONS);
    wr(VERSIONS, MODEL);
    wh(MODEL + 24u, 17);
    wr(CLOCK, (uint32_t)-100);
    wh(CLIP + 16u, 20);
    rider(0);
    rr3d_riders_forget();
}

/* ---- */

/* What the race reads: the parts and the offset as the game alone works them out. */
static void is_own(int i, double pose, int mirrored, const char* name) {
    int same = 1;
    for (uint32_t j = 0; j < 17; j++) {
        const Rot want = g_pose(j, pose, mirrored);
        for (uint32_t k = 0; k < 9; k++)
            same &= (int16_t)psx_mod_read_half(PARTS(i) + j * 24u + 4u + k * 2u) == (int)lround(want.m[k] * 4096);
        same &= psx_mod_read_half(PARTS(i) + j * 24u + 22u) == 0x5A5A;
    }
    for (uint32_t k = 0; k < 3; k++)
        same &= (int16_t)psx_mod_read_half(OBJECT(i) + 32u + k * 2u) == g_offset[k] + (int)(g_offset_a_pose * pose);
    CHECK(same && psx_mod_read_half(OBJECT(i) + 38u) == 0x1234, name);
}
static void race_sees_the_game(void) {
    begin();
    rider(22);
    g_offset[1] = 40;
    for (int i = 0; i < 23; i += 22) wr(RECORD(i) + 16u, 3), wr(RECORD(i) + 32u, 5);
    rr3d_riders_picture();
    work_out(0), done(0);
    work_out(22), done(22);
    CHECK(between(get_part(0, 16), slow(16, 3.5, 0)) < 0.1, "the picture is smooth");
    rr3d_riders_drawn();
    is_own(0, 3, 0, "the race gets the pose of the game");
    is_own(22, 3, 0, "every rider");
    /* another side: the picture fades, the race does not; and what faded was the pose of the last picture */
    event(0, 5, 1, 1, 0);
    tick(5);
    g_offset[1] = -60;
    picture(0);
    CHECK(between(get_part(0, 0), slow(0, 3.5, 0)) < 2, "the fade starts from the picture before");
    rr3d_riders_drawn();
    is_own(0, 3, 1, "no fade for the race");
    memset(at(PARTS(0)), 0x11, 0x400);
    memcpy(g_ram + 0x1F0000, at(PARTS(0)), 0x400);
    rr3d_riders_drawn();
    CHECK(!memcmp(g_ram + 0x1F0000, at(PARTS(0)), 0x400), "put back only once");
    /* a rider that left: its memory belongs to others */
    begin();
    picture(0);
    wr(RECORD(0), OBJECT(1));
    const double kept = get_part(0, 3).m[0];
    wh(PARTS(0) + 3u * 24u + 4u, 77);
    rr3d_riders_drawn();
    CHECK(get_part(0, 3).m[0] * 4096 == 77 && kept != 0, "nothing goes to an object that is not there");
    /* forgotten */
    begin();
    picture(0);
    wh(PARTS(0) + 4u, 77);
    rr3d_riders_forget();
    rr3d_riders_drawn();
    CHECK(get_part(0, 0).m[0] * 4096 == 77, "a loaded state keeps its own poses");
    /* two parts only */
    begin();
    wr(RECORD(0) + 2044u, 0x18001u);
    picture(0);
    wh(PARTS(0) + 24u + 4u, 77);
    wr(PARTS(0) + 17u * 24u + 4u, 0x77777777u);
    rr3d_riders_drawn();
    CHECK(get_part(0, 1).m[0] * 4096 == 77 && rd(PARTS(0) + 17u * 24u + 4u) == 0x77777777u, "only parts of the model");
}
/* A bike has 5 parts, all bits of its mask are set, and the parts of its rider follow. The rider's model can change while
 * the picture is prepared. */
static void behind_the_bike(int parts, double degrees, uint32_t pointer) {
    for (int j = parts; j < 18; j++) {
        put_part(0, (uint32_t)j, axis_turn(1, 2, 3, degrees + j));
        wr(PARTS(0) + (uint32_t)j * 24u, pointer + (uint32_t)j);
    }
    memcpy(g_ram + 0x1F0000, at(PARTS(0)), 0x400);
}
static int untouched(int parts) {
    const size_t from = (size_t)parts * 24u;
    return !memcmp(g_ram + 0x1F0000 + from, at(PARTS(0)) + from, 0x400 - from);
}
static void a_bike_has_few_parts(void) {
    for (int parts = 5; parts >= 1; parts -= 4) {
        begin();
        wr(RECORD(0) + 2044u, 0xFFFFFFFFu);
        wh(MODEL + 24u, parts);
        g_clip_parts = (uint32_t)parts;
        wr(RECORD(0) + 16u, 4);
        wr(RECORD(0) + 32u, 5);
        for (int i = 0; i < 6; i++) {
            if (i == 2) event(0, 7, 1, 1, 0); /* fades */
            tick(5);
            behind_the_bike(parts, 10 * i, 0xBBBB0000u);
            picture(0);
            if (i < 2) CHECK(between(get_part(0, 0), slow(0, 4.5, 0)) < 0.1, "the bike is smooth, too");
            CHECK(untouched(parts), "the picture leaves the parts of the rider alone");
            behind_the_bike(parts, 90, 0xCCCC0000u); /* another model */
            rr3d_riders_drawn();
            CHECK(untouched(parts), "nothing old goes back to the parts of the rider");
            const Rot want = slow((uint32_t)parts - 1u, 4, i >= 2);
            CHECK(between(get_part(0, (uint32_t)parts - 1u), want) < 0.05, "the last part of the bike gets the pose of the game");
        }
    }
}
/* The game works out a pose that stands still only once, for the coarser models. */
static void poses_that_stand_still(void) {
    begin();
    *at(OBJECT(0) + 9u) = 0;
    wr(RECORD(0) + 16u, 4);
    picture(0);
    rr3d_riders_drawn();
    CHECK(*at(EVENTS(0) + 2u) == 0x20u, "worked out");
    event(0, 6, 1, 1, 0); /* a new clip */
    double last = 0;
    for (int i = 0; i < 12; i++) {
        tick(5);
        picture(0);
        const double from = between(get_part(0, 0), slow(0, 4, 0));
        CHECK(from >= last - 0.1, "the picture goes on fading");
        CHECK(i == 0 ? from < 2 : i == 5 ? from > 4 && from < 14 : 1, "softly");
        last = from;
        CHECK(*at(EVENTS(0) + 2u) == 0x21u, "the flag of the game, as the game leaves it");
        rr3d_riders_drawn();
        is_own(0, 4, 1, "the race sees the new clip at once");
    }
    CHECK(fabs(last - 16) < 0.2, "and arrives");
    /* two pictures, and the scene between them was not drawn */
    event(0, 7, 1, 0, 0);
    picture(0);
    CHECK(between(get_part(0, 0), slow(0, 4, 1)) < 2, "it fades");
    tick(5);
    picture(0);
    rr3d_riders_drawn();
    is_own(0, 4, 0, "still the pose of the game");
    /* the model came nearer, so that the game blends its poses: the flag stays as it was */
    *at(OBJECT(0) + 9u) = 1;
    picture(0);
    CHECK(*at(EVENTS(0) + 2u) == 0x20u, "the flag of an event that began far away");
}
/* The game makes the box for collisions from the body and the offset while it prepares the picture. */
static void on_foot(void) {
    begin();
    wr(OBJECT(0) + 52u, 0);
    wr(RECORD(0) + 16u, 4);
    wr(RECORD(0) + 32u, 5);
    g_offset[0] = 100;
    g_offset_a_pose = 50;
    for (int i = 0; i < 14; i++) {
        if (i == 3) event(0, 7, 1, 1, 0), g_offset[0] = -900;
        tick(5);
        picture(0);
        CHECK(between(get_part(0, 0), slow(0, 4, i >= 3)) < 0.05, "the body is the game's own in every picture");
        CHECK((int16_t)psx_mod_read_half(OBJECT(0) + 32u) == g_offset[0] + 200, "its place, too");
        const double arm = between(get_part(0, 5), slow(5, 4.5, i >= 3));
        CHECK(i == 3 ? arm > 16 : i < 3 || i > 12 ? arm < 0.1 : 1, "arms and legs are smooth");
        rr3d_riders_drawn();
        is_own(0, 4, i >= 3, "and the race gets the pose of the game");
    }
}
static void off_is_off(void) {
    begin();
    g_active = 0;
    const int calls = g_own_calls;
    static uint8_t kept[sizeof g_ram];
    picture(0);
    memcpy(kept, g_ram, sizeof kept);
    rr3d_riders_drawn();
    CHECK(!memcmp(kept, g_ram, sizeof kept) && g_own_calls == calls, "off: no second pose");
}

static void blends_every_model(void) {
    begin();
    wr(RECORD(0) + 16u, 3);
    for (int rest = 0; rest <= 10; rest += 5) {
        wr(RECORD(0) + 32u, (uint32_t)rest);
        picture(0);
        CHECK(fabs(g_shown_pose - (3 + rest / 10.0)) < 0.001, "the time inside a pose counts, without the flag of the game");
        tick(5);
    }
    wr(RECORD(0) + 32u, 25);
    picture(0);
    CHECK(g_shown_pose > 3.99 && g_shown_pose < 4, "never past the next pose");
    event(0, 5, 1, 1, 0);
    picture(0);
    CHECK(g_shown_side == 1, "the side of the clip stays");
    wr(RECORD(0) + 24u, 0);
    picture(0);
    CHECK(g_shown_pose == 3, "no ticks: as the game does it");
    wr(RECORD(0) + 24u, 10);
    g_active = 0;
    picture(0);
    CHECK(g_shown_pose == 3, "off: as the game does it");
}
static void blends_clips(void) {
    begin();
    event(0, 0, 4, 0, 8);
    double last = -1;
    for (int t = 0; t < 80; t += 5) {
        wr(RECORD(0) + 16u, (uint32_t)(t / 10));
        wr(RECORD(0) + 32u, (uint32_t)(t % 10));
        picture(0);
        CHECK(fabs(g_shown_pose - t / 80.0) < 0.001, "from clip to clip in even steps");
        CHECK(g_shown_pose > last, "every picture moves");
        last = g_shown_pose;
        tick(5);
    }
    wr(RECORD(0) + 16u, 9);
    picture(0);
    CHECK(g_shown_pose == 1, "never past the end");
    event(0, 0, 4, 0, -1);
    g_active = 0;
    event(0, 0, 4, 0, 8);
    wr(RECORD(0) + 16u, 2);
    picture(0);
    CHECK(fabs(g_shown_pose - 0.25) < 0.001, "off: as the game does it");
}
/* The game: whole poses, at most two at a race step. */
static void lean_step(int lean, int side) {
    const int target = 19 * lean >> 16, now = (int)rd(RECORD(0) + 16u);
    wr(BIKE + 684u, (uint32_t)lean);
    *at(EVENTS(0) + 2) = (uint8_t)side;
    wr(RECORD(0) + 16u, (uint32_t)(target > now + 2 ? now + 2 : target < now - 2 ? now - 2 : target));
}
static void follows_the_lean(void) {
    for (int state = 18; state <= 20; state++) {
        begin();
        wh(OBJECT(0) + 524u, state);
        double last = 0;
        lean_step(600, 0);
        picture(0);
        for (int i = 1; i <= 60; i++) { /* leans in slowly: 600 a step, 0.17 poses */
            lean_step(600 + i * 600, 0);
            g_halfway = 300;
            tick(5);
            picture(0);
            const double exact = 19 * (300 + i * 600) / 65536.0;
            CHECK(g_shown_pose < exact && g_shown_pose > exact - 0.7 && g_shown_pose > last, "halfway lean, a little behind");
            if (i > 20) CHECK(fabs(g_shown_pose - last - 0.087) < 0.002, "even steps in halfway pictures");
            last = g_shown_pose;
            g_halfway = 0;
            tick(5);
            picture(0);
            CHECK(g_shown_pose < 19 * (600 + i * 600) / 65536.0 && g_shown_pose > last, "lean, a little behind");
            if (i > 20) CHECK(fabs(g_shown_pose - last - 0.087) < 0.002, "even steps in the other pictures");
            CHECK(g_shown_side == 0, "side of the lean");
            last = g_shown_pose;
        }
        for (int i = 0; i < 40; i++) { tick(5); picture(0); CHECK(g_shown_pose < 19 * 36600 / 65536.0 + 0.001, "never swings over"); }
        CHECK(fabs(g_shown_pose - 19 * 36600 / 65536.0) < 0.001, "exact when the lean stays");
        lean_step(0x4000, 0);
        picture(0);
        CHECK(fabs(g_shown_pose - 19 * 36600 / 65536.0) < 0.001, "the clock stands still: so does the lean");
    }
    /* the lean jumps from 0 to 1.5 poses */
    begin();
    wh(OBJECT(0) + 524u, 18);
    lean_step(1, 0);
    picture(0);
    double before = g_shown_pose;
    for (int i = 0; i < 40; i++) {
        lean_step(5174, 0);
        tick(5);
        picture(0);
        CHECK(g_shown_pose - before < 0.25 && g_shown_pose > before - 0.001, "a jump of the lean is spread");
        before = g_shown_pose;
    }
    CHECK(fabs(before - 1.5) < 0.01, "and arrives");
    /* a fast change: one pose for a picture, and through the middle to the other side */
    begin();
    wh(OBJECT(0) + 524u, 18);
    wr(RECORD(0) + 16u, 9);
    lean_step(65536 / 2, 1);
    picture(0);
    double last = g_shown_pose;
    CHECK(fabs(last - 9.5) < 0.001 && g_shown_side == 1, "starts at the lean");
    for (int i = 0; i < 60; i++) {
        lean_step(65536 / 2, i < 8); /* the other side from step 8 */
        for (int k = 0; k < 2; k++) {
            tick(5);
            picture(0);
            const double now = g_shown_side ? g_shown_pose : -g_shown_pose;
            CHECK(fabs(now - last) < 1.001, "at most one pose for a picture");
            last = now;
        }
    }
    CHECK(fabs(last + 9.5) < 0.01, "arrives on the other side");
    lean_step(65536, 0);
    for (int i = 0; i < 60; i++) { lean_step(70000, 0); tick(5); picture(0); }
    CHECK(fabs(g_shown_pose - 19) < 0.01, "never past the last pose");
    /* not leaning */
    static const struct { int state, lean, kind; const char* name; } NOT[] = {
        {17, 40000, 1, "state 17"}, {21, 40000, 1, "state 21"}, {18, 0, 1, "no lean"}, {18, 40000, 2, "another kind"}};
    for (int i = 0; i < 4; i++) {
        begin();
        wh(OBJECT(0) + 524u, NOT[i].state);
        wr(BIKE + 684u, (uint32_t)NOT[i].lean);
        event(0, 5, NOT[i].kind, 0, 0);
        wr(RECORD(0) + 16u, 4);
        picture(0);
        CHECK(g_shown_pose == 4, NOT[i].name);
    }
    begin();
    wh(OBJECT(0) + 524u, 18);
    wh(CLIP + 16u, 1);
    wr(BIKE + 684u, 40000);
    wr(RECORD(0) + 32u, 5);
    picture(0);
    CHECK(fabs(g_shown_pose - 0.5) < 0.001, "a clip with one pose has no lean");
}
/* Clip 5 and clip 6 are 40 degrees apart in every part. */
static double g_apart = 40;
static Rot two_clips(uint32_t part, double pose, int mirrored) {
    (void)pose;
    (void)mirrored;
    return axis_turn(part % 3 == 0, part % 3 == 1, part % 3 == 2, 60.0 * part + (*at(EVENTS(0)) == 6 ? g_apart : 0));
}
static void fades(void) {
    begin();
    g_pose = two_clips;
    picture(0);
    const uint8_t clip = 6;
    Rot from[17], last[17];
    for (uint32_t j = 0; j < 17; j++) from[j] = last[j] = get_part(0, j);
    CHECK(between(from[4], two_clips(4, 0, 0)) < 0.1, "nothing to fade: the pose of the game");
    *at(EVENTS(0)) = clip;
    g_offset[0] = 100; g_offset[1] = -60; g_offset[2] = 7;
    picture(0); /* the clock stands still */
    for (uint32_t j = 0; j < 17; j++) CHECK(between(get_part(0, j), from[j]) < 0.2, "no time passed: the picture before");
    CHECK(rd(OBJECT(0) + 32u) == 0 && psx_mod_read_half(OBJECT(0) + 36u) == 0, "nor did the body move");
    double left = 40;
    for (int t = 5; t <= 60; t += 5) {
        tick(5);
        picture(0);
        for (uint32_t j = 0; j < 17; j++) {
            const Rot now = get_part(0, j);
            const double to_go = between(now, two_clips(j, 0, 0));
            CHECK(between(now, last[j]) < 6.5, "no part jumps");
            if (t >= 48) CHECK(to_go < 0.1, "over after 48 ticks");
            if (!j) {
                if (t < 48) CHECK(to_go < left && to_go > 0.1, "it gets less in every picture");
                left = to_go;
            }
            last[j] = now;
        }
        if (t == 25) CHECK((int16_t)psx_mod_read_half(OBJECT(0) + 32u) > 45 && (int16_t)psx_mod_read_half(OBJECT(0) + 34u) < -25,
                           "the body is on its way");
    }
    CHECK(rd(OBJECT(0) + 32u) == ((uint32_t)(uint16_t)-60 << 16 | 100u) && rd(OBJECT(0) + 36u) == 0x12340007u,
          "the body arrived, the half-word behind it stays");
    for (uint32_t j = 0; j < 18; j++)
        CHECK(rd(PARTS(0) + j * 24u) == 0xAAAA0000u + j && psx_mod_read_half(PARTS(0) + j * 24u + 22u) == 0x5A5A,
              "the rest of a part stays");
    CHECK(rr3d_riders_fades() >= 1, "counted");
    /* a second jump in the middle of a fade starts at the picture shown */
    *at(EVENTS(0)) = 5;
    tick(5); picture(0); tick(5); picture(0);
    const Rot middle = get_part(0, 0);
    *at(EVENTS(0)) = 6;
    picture(0);
    CHECK(between(get_part(0, 0), middle) < 0.3, "a jump during a fade");
}
/* Any two turns less than 120 degrees apart: the picture before comes back exactly. */
static Rot g_any[2];
static Rot any_turn(uint32_t part, double pose, int mirrored) {
    (void)part; (void)pose; (void)mirrored;
    return g_any[*at(EVENTS(0)) == 6];
}
static void all_turns(void) {
    unsigned seed = 5;
    int faded = 0, kept = 0;
    for (int n = 0; n < 400; n++) {
        double v[8];
        for (int k = 0; k < 8; k++) { seed = seed * 1103515245u + 12345u; v[k] = (double)(seed >> 16 & 0x7FFF) / 16384 - 1; }
        begin();
        g_pose = any_turn;
        g_any[0] = axis_turn(v[0], v[1], v[2] + 0.001, v[3] * 180);
        g_any[1] = axis_turn(v[4], v[5], v[6] + 0.001, v[7] * 180);
        const double apart = between(g_any[0], g_any[1]);
        picture(0);
        *at(EVENTS(0)) = 6;
        picture(0);
        if (apart < 118) { CHECK(between(get_part(0, 3), g_any[0]) < 0.3, "the picture before"); faded++; }
        if (apart > 122) { CHECK(between(get_part(0, 3), g_any[1]) < 0.1, "too far apart: shown at once"); kept++; }
    }
    CHECK(faded > 50 && kept > 50, "both were tried");
}
static int shows_new_clip(void) { return between(get_part(0, 2), two_clips(2, 0, 0)) < 0.1; }
static void no_fade(void) {
    for (int what = 0; what < 9; what++) {
        begin();
        rider(1);
        g_pose = two_clips;
        picture(0);
        *at(EVENTS(0)) = 6;
        switch (what) {
        case 0: rr3d_riders_picture(); break;                                   /* a picture without the rider */
        case 1: wr(RECORD(0), OBJECT(1)); wr(OBJECT(1) + 4u, PARTS(0)); break;  /* another rider in this record */
        case 2: wr(OBJECT(0) + 52u, 0x80131800u); break;                        /* on another bike */
        case 3: rr3d_riders_forget(); break;                                    /* a savestate */
        case 4: tick(-5); break;                                                /* the clock went back */
        case 5: g_active = 0; break;
        case 6: *at(EVENTS(0)) = 5; g_apart = 40; break;                        /* the same clip */
        case 7: tick(48); break;                                                /* too long ago */
        case 8: break;                                                          /* the check can fail */
        }
        picture(0);
        CHECK(shows_new_clip() == (what != 8), "nothing fades here, except in the last case");
    }
    /* the hook at the end runs for riders without a new pose too */
    begin();
    picture(0);
    static uint8_t kept[sizeof g_ram];
    memcpy(kept, g_ram, sizeof g_ram);
    *at(EVENTS(0)) = 6;
    kept[EVENTS(0) & 0x1FFFFFu] = 6;
    rr3d_riders_picture();
    done(0);
    rider(23);
    wr(RECORD(23) + 32u, 5);
    memcpy(kept, g_ram, sizeof g_ram);
    g_cpu.gpr[16] = RECORD(23);
    site(0x80091BECu, 0x26310001u);
    CHECK(!memcmp(kept, g_ram, sizeof g_ram), "no pose, no change");
    work_out(23);
    CHECK(g_shown_pose == 0, "only for the 23 records");
    begin();
    g_pose = two_clips;
    picture(0);
    *at(EVENTS(0)) = 6;
    picture(0);
    tick(20);
    rr3d_riders_drawn();
    memcpy(kept, g_ram, sizeof g_ram);
    rr3d_riders_picture();
    done(0);
    CHECK(!memcmp(kept, g_ram, sizeof g_ram), "a rider without a new pose does not fade on");
}
static void parts_that_stay(void) {
    begin();
    g_pose = two_clips;
    wr(RECORD(0) + 2044u, 0x129); /* the coarsest model: parts 0, 3, 5 and 8 */
    for (uint32_t k = 0; k < 9; k++) wh(PARTS(0) + 24u + 4u + k * 2u, 111);
    picture(0);
    wr(RECORD(0) + 2044u, 0x1FFFF & ~2u); /* a finer model: part 2 was not shown before */
    *at(EVENTS(0)) = 6;
    picture(0);
    CHECK(shows_new_clip(), "a part without a picture before");
    CHECK(between(get_part(0, 3), two_clips(3, 0, 0)) > 30, "a part with one");
    CHECK(psx_mod_read_half(PARTS(0) + 24u + 4u) == 111, "a part that the model does not have");
    /* mirrored and flat parts are no turns */
    for (int flat = 0; flat < 2; flat++) {
        begin();
        g_pose = any_turn;
        g_any[0] = axis_turn(0, 0, 1, 20);
        g_any[1] = axis_turn(0, 0, 1, 50);
        for (int k = 0; k < 3; k++) g_any[1].m[6 + k] *= flat ? 0 : -1;
        picture(0);
        *at(EVENTS(0)) = 6;
        picture(0);
        CHECK(fabs(get_part(0, 3).m[8] - (flat ? 0 : -1)) < 0.001 && fabs(get_part(0, 3).m[0] - g_any[1].m[0]) < 0.001,
              "not a turn: left alone");
    }
}
static Rot wide(uint32_t part, double pose, int mirrored) { return axis_turn(1, part, 0, (mirrored ? -10 : 10) * pose); }
static void clip_starts_again(void) {
    begin();
    g_pose = wide;
    wr(RECORD(0) + 16u, 9);
    picture(0);
    const Rot last = get_part(0, 1);
    wr(RECORD(0) + 16u, 0);
    tick(5);
    picture(0);
    CHECK(between(last, get_part(0, 1)) < 5, "from the last pose to the first one");
    begin();
    g_pose = wide;
    wr(RECORD(0) + 16u, 9);
    picture(0);
    wr(RECORD(0) + 16u, 8);
    picture(0);
    CHECK(between(get_part(0, 1), wide(1, 8, 0)) < 0.1, "one pose back is no jump");
    /* the lean may go back by more than one pose in the record of the game */
    begin();
    g_pose = wide;
    wh(OBJECT(0) + 524u, 18);
    wr(RECORD(0) + 16u, 9);
    lean_step(65536 / 2, 0);
    picture(0);
    const unsigned long long n = rr3d_riders_fades();
    lean_step(65536 / 4, 0);
    picture(0);
    CHECK(rr3d_riders_fades() == n, "leaning less is no jump");
    /* the other side starts with a fade */
    begin();
    g_pose = wide;
    wh(OBJECT(0) + 524u, 18);
    lean_step(3000, 0);
    picture(0);
    lean_step(3000, 1);
    for (int i = 0; i < 20; i++) { tick(5); picture(0); }
    CHECK(g_shown_side == 1 && rr3d_riders_fades() == n + 1, "the other side");
}

int main(void) {
    rr3d_riders_register("test");
    CHECK(g_sites == 4, "four hooks");
    race_sees_the_game();
    a_bike_has_few_parts();
    poses_that_stand_still();
    on_foot();
    off_is_off();
    blends_every_model();
    blends_clips();
    follows_the_lean();
    fades();
    all_turns();
    no_fade();
    parts_that_stay();
    clip_starts_again();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
