/* A synthetic processor calls the registered hooks of the steady geometry plugin; a small stand-in for PGXP notes which
 * corner goes where. Registers and offsets of the sites are checked against the instruction words. No disc data.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_geometry_test.c src/rr3d_geometry.c -o build-win/rr3d_geometry_test.exe */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "pgxp.h"

#define MODE 0x8010F640u
#define WARM_UP 0x8010F643u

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
uint32_t psx_mod_read_word(uint32_t a) { uint32_t v; memcpy(&v, g_ram + (a & 0x1FFFFFu), 4); return v; }
uint8_t psx_mod_read_byte(uint32_t a) { return g_ram[a & 0x1FFFFFu]; }
static void word(uint32_t a, uint32_t v) { memcpy(g_ram + (a & 0x1FFFFFu), &v, 4); }

static int g_original, g_forced = -1, g_all;
int psx_mod_option_is(const char* id, const char* v) {
    return !strcmp(id, "geometry") && !strcmp(v, "original") && g_original;
}
int psx_mod_option_bool(int choice, const char* env) {
    if (!strcmp(env, "RR3D_GEOMETRY_ALL")) return g_all;
    return !strcmp(env, "RR3D_GEOMETRY") && g_forced >= 0 ? g_forced : choice;
}

static int g_manual, g_manual_calls, g_requests, g_projection, g_texture, g_culling;
void pgxp_set_manual_transport(int on) { g_manual = on; g_manual_calls++; }
void pgxp_mod_request(int on, int cpu_mode, int culling) { g_requests += on == 1 && cpu_mode == 0 && culling == 1; }
void gte_geometry_correction_set(int on) { g_projection = on; }
void gpu_texture_correction_set(int on) { g_texture = on; }
void pgxp_set_culling(int on) { g_culling = on; }

/* PGXP knows a corner at an address when g_known says so. A receipt remembers the address it came from. */
#define BAD 0x1FFFFFFCu
static struct { uint32_t address, value; int reg; } g_table;
static uint32_t g_dropped, g_to[4], g_from[4], g_gte[16];
static int g_published, g_store_fails, g_word_order;
int pgxp_store_flagged_gte_sxy(uint32_t a, uint8_t r, uint32_t source, uint32_t stored) {
    CHECK(source == stored, "the game stores the corner as it is");
    if (g_store_fails) return 0;
    g_table.address = a;
    g_table.value = source;
    g_table.reg = r;
    return 1;
}
void pgxp_invalidate_word(uint32_t a) { g_dropped = a; }
int pgxp_native_capture_words(const uint32_t* a, const uint32_t* v, PGXPNativeWord* out, uint32_t n) {
    if (n < 1 || n > 4) return 0;
    for (uint32_t i = 0; i < n; i++)
        if (a[i] == BAD) return 0;
    for (uint32_t i = 0; i < n; i++) {
        memset(&out[i], 0, sizeof out[i]);
        out[i].word.address = a[i];
        out[i].word.value = v[i];
        out[i].word.valid = 1;
        g_word_order += v[i] == psx_mod_read_word(a[i]);
    }
    return 1;
}
int pgxp_native_publish_words(const uint32_t* to, const PGXPNativeWord* w, uint32_t n) {
    g_published = (int)n;
    for (uint32_t i = 0; i < n && i < 4; i++) {
        g_to[i] = to[i];
        g_from[i] = w[i].word.address;
    }
    return 1;
}
int pgxp_native_import_sxy(uint32_t r, const PGXPNativeWord* w) {
    CHECK(r >= 12 && r <= 14, "only the three projected corners");
    g_gte[r & 15] = w->word.address;
    return 1;
}

static PSXModCommandFn g_debug;
static PSXModActivationCallback g_activate, g_loaded;
static PSXModOptionChangedCallback g_changed;
static PSXModVBlankCallback g_refresh;
static int g_named;
static struct {
    uint32_t address, instruction;
    PSXGamePgxpInstructionObserver observe;
    int (*enabled)(void);
} g_hooks[128];
static int g_count;
static int id_ok(const char* id) { return !strcmp(id, "rr3d.geometry") && ++g_named; }
int psx_mod_register_command(const char* n, PSXModCommandFn f) {
    g_debug = f;
    return !strcmp(n, "rr3d_geometry") && ++g_named;
}
int psx_mod_register_activation_plugin(const char* id, PSXModActivationCallback f) { g_activate = f; return id_ok(id); }
int psx_mod_register_savestate_plugin(const char* id, PSXModActivationCallback f) { g_loaded = f; return id_ok(id); }
int psx_mod_register_vblank_plugin(const char* id, PSXModVBlankCallback f) { g_refresh = f; return id_ok(id); }
int psx_mod_register_option_changed_plugin(const char* id, PSXModOptionChangedCallback f) {
    g_changed = f;
    return id_ok(id);
}
int psx_game_register_pgxp_instruction(uint32_t a, uint32_t w, PSXGamePgxpInstructionObserver f, int (*enabled)(void)) {
    if (g_count >= 128) return 0;
    g_hooks[g_count].address = a;
    g_hooks[g_count].instruction = w;
    g_hooks[g_count].observe = f;
    g_hooks[g_count++].enabled = enabled;
    return 1;
}

/* ---- a processor whose registers point to places of their own ---- */
static struct CPUState cpu;
static uint32_t place(int r) { return 0x80100000u + (uint32_t)r * 0x1000u; }
static void fresh(void) {
    for (int r = 1; r < 32; r++) cpu.gpr[r] = place(r);
    for (int r = 0; r < 32; r++) cpu.gte_data[r] = 0x00100000u + (uint32_t)r;
    for (int r = 1; r < 32; r++)
        for (int o = -32; o < 300; o += 4) word(place(r) + (uint32_t)o, (uint32_t)(r << 16 | (o & 0xFFFF)));
    memset(&g_table, 0, sizeof g_table);
    memset(g_gte, 0, sizeof g_gte);
    g_published = 0;
    g_dropped = 0;
}
static int hook(uint32_t a) {
    for (int i = 0; i < g_count; i++)
        if (g_hooks[i].address == a) {
            g_hooks[i].observe(&cpu, a);
            return 1;
        }
    CHECK(0, "no hook at this address");
    return 0;
}
static int from4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return g_published == 4 && g_from[0] == a && g_from[1] == b && g_from[2] == c && g_from[3] == d;
}
static int to4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return g_published == 4 && g_to[0] == a && g_to[1] == b && g_to[2] == c && g_to[3] == d;
}
static int is(const char* text) {
    char reply[200];
    g_debug("", reply, sizeof reply);
    return strstr(reply, text) != NULL;
}

/* Each site takes its first corner exactly where its own instruction loads or stores it. */
static void sites(void) {
    int tables = 0, copies = 0, areas = 0;
    for (int i = 0; i < g_count; i++) {
        const uint32_t a = g_hooks[i].address, w = g_hooks[i].instruction;
        const uint32_t at = place((int)(w >> 21 & 31)) + (uint32_t)(int32_t)(int16_t)w;
        CHECK(i == 0 || a > g_hooks[i - 1].address, "in order of address");
        if (a == 0x80031A10u || a == 0x80031AD8u || a == 0x80031B64u || a == 0x800322ECu || w == 0x4B400006u) continue;
        fresh();
        hook(a);
        if (w >> 26 == 58) { /* the GTE stores a corner */
            CHECK(g_table.address == at && g_table.reg == (int)(w >> 16 & 31), "corner of the GTE into the table");
            CHECK(g_table.value == cpu.gte_data[w >> 16 & 31], "value of that register");
            tables++;
        } else if (w >> 26 == 43) { /* by way of register t0 */
            CHECK(g_table.address == at && g_table.reg == 14, "last corner into the table");
            tables++;
        } else if (g_published) {
            CHECK(w >> 26 == 35 && g_from[g_published == 1 ? 0 : g_published - 1] ==
                  (a == 0x8002925Cu ? place(22) + 24u : at), "copies what the instruction loads");
            for (int k = 1; k < g_published; k++) CHECK(g_to[k] > g_to[k - 1], "corners of a packet in order");
            for (int k = 0; k < g_published; k++) CHECK(g_to[k] % 4 == 0 && g_from[k] != g_to[k], "a word elsewhere");
            copies += g_published;
        } else {
            CHECK(w >> 26 == 35 && !g_gte[12] && !g_gte[13] && !g_gte[14], "not before the game has moved the corners");
            hook(a + 0x20u);
            CHECK(g_gte[12] == at && g_gte[13] == place(3) && g_gte[14] == place(2), "area test");
            areas++;
        }
    }
    CHECK(tables == 25 && copies == 71 && areas == 10, "every place of the game's code");
}
static void copies(void) {
    fresh(); /* a split road face with four corners */
    hook(0x80028970u);
    CHECK(from4(place(16) + 24, place(17) + 24, place(18) + 24, place(19) + 24), "sources of four corners");
    CHECK(to4(place(5) + 8, place(5) + 20, place(5) + 32, place(5) + 44),
          "places in a packet with colours");
    fresh();
    hook(0x8002925Cu);
    CHECK(from4(place(17) + 24, place(16) + 24, place(19) + 24, place(22) + 24), "face of one colour");
    CHECK(to4(place(3) + 8, place(3) + 12, place(3) + 16, place(3) + 20), "its packet");
    fresh(); /* the shadow of a bike: its corners lie on the stack */
    hook(0x800322ECu);
    CHECK(from4(place(29) + 264, place(29) + 268, place(29) + 276, place(29) + 272), "corners of the shadow");
    CHECK(to4(place(5) + 8, place(5) + 16, place(5) + 24, place(5) + 32),
          "packet of the shadow");
    fresh();
    g_store_fails = 1;
    hook(0x80028188u);
    g_store_fails = 0;
    CHECK(!g_table.address && g_dropped == place(2), "no exact corner: forget what was there before");
    fresh();
    cpu.gpr[2] = BAD;
    hook(0x8002012Cu);
    CHECK(!g_published, "nothing known, nothing told");
}
static void faces(void) {
    fresh();
    hook(0x80031A10u);
    CHECK(!g_gte[12], "not yet");
    hook(0x80031A44u);
    CHECK(g_gte[12] == place(6) && g_gte[13] == place(11) && g_gte[14] == place(8), "area test of an object");
    CHECK(!g_published, "a face is only told once it is drawn");
    cpu.gpr[6] = cpu.gpr[8] = cpu.gpr[9] = cpu.gpr[11] = 0x00200010u; /* the loads have replaced the addresses */
    hook(0x80031AD8u);
    CHECK(from4(place(6), place(11), place(8), place(9)), "four corners of an object");
    CHECK(to4(place(5) - 20, place(5) - 12, place(5) + 4, place(5) - 4),
          "their places");
    g_published = 0;
    hook(0x80031AD8u);
    CHECK(!g_published, "each face once");
    fresh();
    cpu.gpr[9] = BAD;
    hook(0x80031A10u);
    hook(0x80031B64u);
    CHECK(g_published == 3 && g_from[2] == place(8) && g_to[0] == place(5) - 20 && g_to[1] == place(5) - 12 &&
          g_to[2] == place(5) - 4, "a triangle without a fourth corner");
    g_published = 0;
    fresh();
    cpu.gpr[9] = BAD;
    hook(0x80031A10u);
    hook(0x80031AD8u);
    CHECK(!g_published, "three corners are no square");
    fresh();
    hook(0x80031A10u);
    cpu.gpr[6] = BAD;
    hook(0x80031A10u);
    g_published = 0;
    hook(0x80031B64u);
    CHECK(!g_published, "an unknown face does not get the corners of the one before");
    memset(g_gte, 0, sizeof g_gte);
    hook(0x80031A44u);
    CHECK(!g_gte[12], "no corners, no exact area");
    fresh();
    hook(0x80031A10u);
    g_loaded();
    hook(0x80031AD8u);
    CHECK(!g_published, "a savestate starts anew");
}
static void race(int mode, int warm_up) {
    g_ram[MODE & 0x1FFFFF] = (uint8_t)mode;
    g_ram[WARM_UP & 0x1FFFFF] = (uint8_t)warm_up;
    g_refresh();
}
static void option(void) {
    int (*enabled)(void) = g_hooks[0].enabled;
    g_original = 1;
    g_activate();
    race(1, 0);
    CHECK(!g_requests && !g_manual && !enabled() && is("\"on\":0"), "original: nothing runs");
    g_original = 0;
    CHECK(g_changed("geometry", "steady") == 1 && !g_projection, "a change waits for the refresh");
    race(1, 0);
    CHECK(g_projection && g_texture && g_culling && g_manual && enabled(), "steady in a race");
    const int calls = g_manual_calls;
    race(1, 0);
    CHECK(g_manual_calls == calls, "no change, no call: each call forgets all corners");
    race(1, 1);
    CHECK(!g_manual && !enabled() && g_projection, "loading: PGXP follows everything");
    race(1, 0);
    CHECK(g_manual, "race");
    race(2, 0);
    CHECK(!g_manual, "menu");
    race(1, 0);
    g_original = 1;
    g_changed("geometry", "original");
    race(1, 0);
    CHECK(!g_projection && !g_texture && !g_culling && !g_manual && !enabled(), "original again");
    g_original = 0;
    g_activate();
    CHECK(g_requests == 1 && !g_manual, "asks for PGXP with the area test on exact places");
    race(1, 0);
    CHECK(g_manual, "race after the start");
    g_ram[MODE & 0x1FFFFF] = 2;
    g_loaded();
    CHECK(!g_manual, "a savestate of a menu");
    g_ram[MODE & 0x1FFFFF] = 1;
    g_loaded();
    CHECK(g_manual, "a savestate of a race");
    g_forced = 0;
    g_activate();
    race(1, 0);
    CHECK(!g_manual && g_requests == 1, "switched off for a test run");
    g_forced = -1;
    g_all = 1;
    g_activate();
    race(1, 0);
    CHECK(!g_manual && is("\"on\":1") && is("\"by_hand\":0"), "full tracking for a test run");
    g_all = 0;
    g_activate();
    race(1, 0);
    CHECK(is("\"on\":1") && is("\"by_hand\":1"), "by hand");
}

int main(void) {
    CHECK(g_named == 5 && g_count == 110, "all registrations under the right names");
    option();
    sites();
    copies();
    faces();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
