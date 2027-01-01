/* A synthetic rider and animation record call the registered hook of the quick attack plugin on 2 MB of RAM. The
 * game's side is written out again here: how a clip starts and how the clock moves its poses. No disc data is used.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_attack_test.c src/rr3d_attack.c -o build-win/rr3d_attack_test.exe */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define PLAYER_AT 0x800C1D70u
#define BIKE 0x800C5F28u
#define RIVAL (BIKE + 0x4ACu)
#define RIDER 0x800CB348u
#define RIVAL_RIDER 0x800CB700u
#define RECORDS 0x800D9658u
#define SIZE 2392u
#define EVENTS 0x801D0000u
#define CLIP 0x801E0000u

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

/* ---- stand-ins for the framework ---- */
static int g_original, g_forced = -1, g_writes, g_named;
static uint8_t* at(uint32_t a, uint32_t n) {
    CHECK(a >= 0x80000000u && a + n <= 0x80200000u && !(a & (n - 1)), "address in RAM and aligned");
    return g_ram + (a & 0x1FFFFFu & ~(n - 1));
}
uint32_t psx_mod_read_word(uint32_t a) { uint32_t v; memcpy(&v, at(a, 4), 4); return v; }
uint16_t psx_mod_read_half(uint32_t a) { uint16_t v; memcpy(&v, at(a, 2), 2); return v; }
uint8_t psx_mod_read_byte(uint32_t a) { return *at(a, 1); }
void psx_mod_write_word(uint32_t a, uint32_t v) { g_writes++; memcpy(at(a, 4), &v, 4); }
static void put(uint32_t a, uint32_t v) { memcpy(at(a, 4), &v, 4); }
static void put_half(uint32_t a, uint32_t v) { const uint16_t h = (uint16_t)v; memcpy(at(a, 2), &h, 2); }
static void put_byte(uint32_t a, uint32_t v) { *at(a, 1) = (uint8_t)v; }
int psx_mod_option_is(const char* id, const char* v) {
    return !strcmp(id, "attack_speed") && !strcmp(v, "original") && g_original;
}
int psx_mod_option_bool(int choice, const char* env) {
    return !strcmp(env, "RR3D_QUICK_ATTACK") && g_forced >= 0 ? g_forced : choice;
}
static PSXModCommandFn g_debug;
static PSXModActivationCallback g_activate;
static PSXModOptionChangedCallback g_changed;
static PSXModFunctionEntryCallback g_animations;
static int id_ok(const char* id) { return !strcmp(id, "rr3d.quick-attack") && ++g_named; }
int psx_mod_register_command(const char* n, PSXModCommandFn f) { g_debug = f; return !strcmp(n, "rr3d_attack") && ++g_named; }
int psx_mod_register_activation_plugin(const char* id, PSXModActivationCallback f) { g_activate = f; return id_ok(id); }
int psx_mod_register_option_changed_plugin(const char* id, PSXModOptionChangedCallback f) { g_changed = f; return id_ok(id); }
int psx_mod_register_function_entry_plugin(const char* id, uint32_t a, PSXModFunctionEntryCallback f) {
    if (a == 0x80091B98u) g_animations = f;
    return id_ok(id);
}

/* ---- the game ---- */
typedef struct {
    uint32_t number, record, event, kind, flags, own, clip_ticks;
} Clip;
#define PUNCH(...) (Clip){.number = 50, .kind = 1, .clip_ticks = 15, __VA_ARGS__}
#pragma clang diagnostic ignored "-Winitializer-overrides"

static uint32_t record_of(uint32_t n) { return RECORDS + n * SIZE; }
static void start(uint32_t bike, uint32_t rider, Clip c) {
    const uint32_t r = record_of(c.record), e = EVENTS + c.record * 0x1000u + c.event * 12u, clip = CLIP + c.record * 0x100u;
    put(bike + 876u, rider);
    put_half(rider + 524u, c.number);
    put_byte(rider + 526u, c.record);
    put(r, rider);
    put(r + 4u, EVENTS + c.record * 0x1000u);
    put(r + 12u, c.event);
    put(r + 16u, 0);
    put(r + 40u, clip);
    put_half(clip + 18u, c.clip_ticks);
    put_byte(e + 1u, c.kind);
    put_byte(e + 2u, c.flags);
    put_byte(e + 3u, c.own);
    const uint32_t t = c.flags & 8u ? c.own : c.clip_ticks;
    put(r + 24u, t ? t : 10u);
}
static void fresh(void) {
    memset(g_ram, 0, sizeof g_ram);
    put(PLAYER_AT, BIKE);
}
static uint32_t ticks_of(uint32_t n) { return psx_mod_read_word(record_of(n) + 24u); }
static void hook(void) { CPUState c; memset(&c, 0, sizeof c); g_animations(&c, 0x80091B98u); }
/* clock ticks until POSES poses are over, STEP ticks for a picture */
static uint32_t play(uint32_t n, uint32_t poses, uint32_t step) {
    const uint32_t r = record_of(n);
    uint32_t clock = 0, used = 0;
    while (psx_mod_read_word(r + 16u) < poses && clock < 10000u) {
        hook();
        clock += step;
        const uint32_t t = ticks_of(n);
        while (t && clock - used > t) { used += t; put(r + 16u, psx_mod_read_word(r + 16u) + 1u); }
    }
    return clock;
}
static uint32_t once(Clip c) { fresh(); start(BIKE, RIDER, c); hook(); return ticks_of(c.record); }

int main(void) {
    g_activate();
    CHECK(g_named == 4 && g_animations && g_changed && g_debug, "all registered with their names");
    if (!g_animations || !g_changed || !g_debug) return 1;

    /* one pose */
    CHECK(once(PUNCH()) == 10, "15 ticks become 10");
    CHECK(once(PUNCH(.record = 22)) == 10, "the last record");
    CHECK(once(PUNCH(.kind = 2)) == 10, "another kind of event");
    CHECK(once(PUNCH(.event = 3)) == 10, "a later event of the list");
    CHECK(once(PUNCH(.event = 3, .flags = 8, .own = 30)) == 20, "the event names the ticks");
    CHECK(once(PUNCH(.flags = 7, .own = 30)) == 10, "other flags do not");
    CHECK(once(PUNCH(.clip_ticks = 0)) == 6, "no ticks in the clip: 10");
    CHECK(once(PUNCH(.flags = 8)) == 6, "no ticks in the event: 10");
    CHECK(once(PUNCH(.clip_ticks = 1)) == 1, "one tick stays");
    CHECK(once(PUNCH(.kind = 4)) == 15, "a blend between clips stays");

    /* which animations are attacks */
    for (uint32_t n = 0; n < 170; n++)
        CHECK(once(PUNCH(.number = n)) == (n >= 50 && n < 88 ? 10u : 15u), "only attacks");

    /* the whole attack */
    static const uint32_t T[] = {7, 10, 12, 15, 20};
    for (uint32_t i = 0; i < 5; i++)
        for (uint32_t step = 5; step <= 15; step += 5) {
            fresh(); start(BIKE, RIDER, PUNCH(.clip_ticks = T[i]));
            const uint32_t quick = play(0, 24, step), want = 24u * T[i] * 2u / 3u;
            CHECK(quick + 12 >= want && quick <= want + 12 + step, "the whole attack takes two thirds");
        }
    fresh(); start(BIKE, RIDER, PUNCH(.clip_ticks = 10));
    uint32_t sum = 0;
    for (uint32_t p = 0; p < 30; p++) { put(record_of(0) + 16u, p); hook(); sum += ticks_of(0); CHECK(ticks_of(0) - 6u < 2u, "6 or 7"); }
    CHECK(sum == 200, "30 poses of 10 take 200");

    /* rivals, and a record that belongs to another one now */
    fresh(); start(RIVAL, RIVAL_RIDER, PUNCH(.record = 2)); start(BIKE, RIDER, PUNCH(.record = 1)); hook();
    CHECK(ticks_of(2) == 15 && ticks_of(1) == 10, "a rival keeps its speed");
    fresh(); start(BIKE, RIDER, PUNCH(.record = 1)); put(record_of(1), RIVAL_RIDER); hook();
    CHECK(ticks_of(1) == 15, "the record of someone else");
    fresh(); start(BIKE, RIDER, PUNCH()); put(PLAYER_AT, RIVAL); hook();
    CHECK(ticks_of(0) == 15, "the bike of the player is asked for");

    /* the game chose its own ticks */
    fresh(); start(BIKE, RIDER, PUNCH()); put(record_of(0) + 24u, 40); hook();
    CHECK(ticks_of(0) == 40, "special ticks stay");
    fresh(); start(BIKE, RIDER, PUNCH()); put(record_of(0) + 24u, 9); hook();
    CHECK(ticks_of(0) == 9, "special ticks stay, just below");
    fresh(); start(BIKE, RIDER, PUNCH()); put(record_of(0) + 24u, 12); hook();
    CHECK(ticks_of(0) == 12, "special ticks stay, just above");

    /* no race, or memory of something else */
    fresh(); put(PLAYER_AT, 0); g_writes = 0; hook();
    fresh(); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put(BIKE + 876u, 0x12345678u); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put(BIKE + 876u, RIDER + 2u); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put(PLAYER_AT, 0x80200000u); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put_byte(RIDER + 526u, 255); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put_byte(RIDER + 526u, 23); put(record_of(23), RIDER);
    put(record_of(23) + 4u, EVENTS); put(record_of(23) + 40u, CLIP); put(record_of(23) + 24u, 15); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put(record_of(0) + 4u, 0); put(record_of(0) + 24u, 10); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put(record_of(0) + 40u, 0xFFFFFFF0u); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put(record_of(0) + 40u, CLIP + 1u); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put(record_of(0) + 12u, 0x01000000u); hook();
    fresh(); start(BIKE, RIDER, PUNCH()); put(record_of(0) + 16u, 0xFFFFFFFFu); hook();
    CHECK(g_writes == 0, "nothing is written");

    /* the option, also while an attack runs */
    char reply[96];
    g_original = 1; CHECK(g_changed("attack_speed", "original") == 1, "taken at once");
    CHECK(once(PUNCH()) == 15, "original");
    CHECK(g_debug("", reply, sizeof reply) > 0 && strstr(reply, "\"quick\":0"), "reply: original");
    g_forced = 1; g_changed("attack_speed", "original"); CHECK(once(PUNCH()) == 10, "the test switch wins");
    g_forced = 0; g_original = 0; g_changed("attack_speed", "quick"); CHECK(once(PUNCH()) == 15, "the test switch wins, off");
    g_forced = -1; g_activate(); CHECK(once(PUNCH()) == 10, "quick");
    uint32_t before = 0, after = 0;
    g_debug("", reply, sizeof reply); (void)sscanf(reply, "{\"quick\":1,\"shortened\":%u}", &before);
    fresh(); start(BIKE, RIDER, PUNCH()); hook(); hook(); hook();
    g_debug("", reply, sizeof reply); (void)sscanf(reply, "{\"quick\":1,\"shortened\":%u}", &after);
    CHECK(after == before + 1, "one clip is counted once");
    CHECK(g_debug("", reply, 8) == 7 && g_debug("", 0, 0) == 0, "a short reply buffer");

    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
