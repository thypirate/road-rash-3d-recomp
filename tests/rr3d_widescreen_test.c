/* A synthetic race calls the registered hooks of the widescreen plugin on 2 MB of RAM. Addresses and limits are written
 * out again here, so a wrong constant in the plugin fails a check. No disc data is used.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_widescreen_test.c src/rr3d_widescreen.c -o build-win/rr3d_widescreen_test.exe */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define GP 0x800C1760u
#define HILLS 0x80100000u
#define STACK 0x801FF000u
#define PLACES 0x80120000u
#define SIDES 0x80121000u
#define ALL_SIDES 0x80120F00u /* the marks of all pieces; SIDES is a part of it */
#define DEPTHS 0x80130000u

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
uint16_t psx_mod_read_half(uint32_t a) { uint16_t v; memcpy(&v, g_ram + (a & 0x1FFFFFu), 2); return v; }
uint8_t psx_mod_read_byte(uint32_t a) { return g_ram[a & 0x1FFFFFu]; }
void psx_mod_write_word(uint32_t a, uint32_t v) { memcpy(g_ram + (a & 0x1FFFFFu), &v, 4); }
void psx_mod_write_half(uint32_t a, uint16_t v) { memcpy(g_ram + (a & 0x1FFFFFu), &v, 2); }
void psx_mod_write_byte(uint32_t a, uint8_t v) { g_ram[a & 0x1FFFFFu] = v; }

static struct {
    uint32_t a, word;
    PSXModFunctionEntryCallback f;
} g_hook[64];
static int g_hooks, g_wide, g_margin, g_mdec;
static PSXModWorldScenePredicate g_scene;
static PSXModActivationCallback g_activate, g_reset, g_loaded;

int psx_mod_widescreen_view_x_margin(void) { return g_margin; }
int psx_mod_apply_widescreen_options(const char* e, const char* f, const char* g, PSXModWidescreenChoice* o) {
    (void)e; (void)f; (void)g; (void)o;
    return g_wide;
}
void psx_mod_set_world_scene_predicate(PSXModWorldScenePredicate p) { g_scene = p; }
void psx_mod_set_world_scene_uses_mdec(int on) { g_mdec = on; }
static PSXModCommandFn debug;
int psx_mod_register_command(const char* n, PSXModCommandFn f) {
    if (strcmp(n, "rr3d_widescreen")) return 0;
    debug = f;
    return 1;
}
int psx_mod_register_activation_plugin(const char* id, PSXModActivationCallback f) {
    (void)id;
    g_activate = f;
    return 1;
}
int psx_mod_register_session_reset_plugin(const char* id, PSXModActivationCallback f) {
    (void)id;
    g_reset = f;
    return 1;
}
int psx_mod_register_savestate_plugin(const char* id, PSXModActivationCallback f) { (void)id; g_loaded = f; return 1; }
int psx_mod_register_function_entry_plugin(const char* id, uint32_t a, PSXModFunctionEntryCallback f) {
    return psx_mod_register_instruction_plugin(id, a, 0, f);
}
int psx_mod_register_instruction_plugin(const char* id, uint32_t a, uint32_t word, PSXModFunctionEntryCallback f) {
    (void)id;
    g_hook[g_hooks].a = a;
    g_hook[g_hooks].word = word;
    g_hook[g_hooks++].f = f;
    return 1;
}

static CPUState g_cpu;
static void call(uint32_t a) {
    int found = 0;
    for (int i = 0; i < g_hooks; i++) {
        if (g_hook[i].a == a) { g_hook[i].f(&g_cpu, a); found++; }
    }
    CHECK(found == 1, "one hook at the address");
}
static void start(int wide, int m) {
    g_scene = NULL;
    g_mdec = 0;
    g_wide = wide;
    g_margin = m;
    memset(g_ram, 0, sizeof g_ram);
    g_cpu.gpr[28] = GP;
    g_cpu.gpr[29] = STACK;
    psx_mod_write_word(GP + 2664u, HILLS);
    g_activate();
}

/* When is the picture wide? */
static void scenes(void) {
    start(1, 64);
    CHECK(g_scene && !g_scene(), "4:3 until a race picture is drawn");
    CHECK(g_mdec == 1, "loading hills is not a movie");
    call(0x80021E08u);
    CHECK(g_scene(), "a race picture is wide");
    CHECK(g_scene(), "and stays wide without new pictures: the pause menu");
    call(0x8003B7A0u);
    CHECK(!g_scene(), "a loading screen is 4:3");
    call(0x80021E08u);
    g_loaded();
    CHECK(!g_scene(), "after a savestate the next race picture decides");
    call(0x80021E08u);
    g_reset();
    CHECK(!g_scene(), "a new session starts at 4:3");
    start(0, 0);
    CHECK(!g_scene && !g_mdec, "option 4:3: the framework gets nothing");
}
/* The game's own side test after the hook: outside when 21 * x > 16 * z. */
static int outside(uint32_t hook, int reg, int x, int z) {
    g_cpu.gpr[reg] = (uint32_t)x;
    call(hook);
    return 21 * (int32_t)g_cpu.gpr[reg] > 16 * z || 21 * (int32_t)g_cpu.gpr[reg] < -16 * z;
}
static void road(void) {
    static const struct { uint32_t hook; int reg; } T[2] = {{0x80030980u, 5}, {0x80030B44u, 3}};
    for (int i = 0; i < 2; i++) {
        start(1, 64);
        CHECK(!outside(T[i].hook, T[i].reg, 10000, 10000), "16:9 keeps 45 degrees");
        CHECK(!outside(T[i].hook, T[i].reg, -10000, 10000), "on the left too");
        CHECK(outside(T[i].hook, T[i].reg, 10300, 10000), "but not much more");
        CHECK(outside(T[i].hook, T[i].reg, -10300, 10000), "on the left too");
        start(0, 0);
        CHECK(!outside(T[i].hook, T[i].reg, 7600, 10000) && g_cpu.gpr[T[i].reg] == 7600u, "4:3 changes nothing");
        CHECK(outside(T[i].hook, T[i].reg, 7700, 10000), "4:3 has the old edge");
    }
}
static void corners(int m) {
    const int X[] = {-1024, -m - 1, -m, 384 + m, 385 + m, 1023, -1000,
                     -66, -65, -64, -1, 0, 200, 384, 385, 448, 449, 1000};
    const uint32_t n = sizeof X / sizeof X[0];
    start(m > 0, m);
    psx_mod_write_word(STACK + 16u, PLACES);
    psx_mod_write_word(STACK + 20u, SIDES);
    for (uint32_t i = 0; i < n; i++) {
        psx_mod_write_half(PLACES + i * 4u, (uint16_t)X[i]);
        psx_mod_write_byte(SIDES + i, (uint8_t)(0x1Cu | (X[i] < 0 ? 2u : 0u) | (X[i] > 384 ? 1u : 0u)));
    }
    psx_mod_write_byte(SIDES + n, 2); /* past the end */
    g_cpu.gpr[16] = n;
    call(0x80024EFCu);
    for (uint32_t i = 0; i < n; i++) {
        const unsigned want = 0x1Cu | (X[i] < -m ? 2u : 0u) | (X[i] > 384 + m ? 1u : 0u);
        CHECK(psx_mod_read_byte(SIDES + i) == want, "side marks of a corner");
    }
    CHECK(psx_mod_read_byte(SIDES + n) == 2, "only the corners of this piece");
}
/* Corners nearer than 60: the limit shrinks as the view gets wider. */
static int near_wanted(int m) { return m == 137 ? 35 : m == 61 ? 45 : 60; }
static void near_corners(int m) {
    static const uint32_t AT[10] = {0x800281D4u, 0x800286BCu, 0x80028C18u, 0x8002908Cu, 0x8002C7D0u,
                                    0x8002C9D4u, 0x8002CBA4u, 0x8002D4E0u, 0x8002D6E4u, 0x8002D8B4u};
    const int Z[] = {-900, -1, 0, 34, 35, 44, 45, 59, 60, 61, 5000};
    const uint32_t n = sizeof Z / sizeof Z[0];
    const int near = near_wanted(m);
    start(m > 0, m);
    for (int i = 0; i < 10; i++) {
        for (uint32_t j = 0; j < n; j++) {
            g_cpu.gpr[2] = (uint32_t)Z[j];
            call(AT[i]);
            CHECK(((int32_t)g_cpu.gpr[2] < 60) == (Z[j] < near), "a new corner is too near");
        }
        int words = 0;
        for (int k = 0; k < g_hooks; k++) words += g_hook[k].a == AT[i] && g_hook[k].word == 0x2842003Cu;
        CHECK(words == 1, "the instruction at the hook");
    }
    for (uint32_t j = 0; j < n; j++) {
        g_cpu.gpr[3] = (uint32_t)(Z[j] * 16);
        g_cpu.gpr[2] = Z[j] < 60;
        call(0x80030994u);
        CHECK(g_cpu.gpr[2] == (uint32_t)(Z[j] < near), "a corner of a whole piece is too near");
        g_cpu.gpr[3] = (uint32_t)(near * 16 - 1);
        g_cpu.gpr[2] = 1;
        call(0x80030994u);
        CHECK(g_cpu.gpr[2] == 1, "just inside the limit");
    }
    psx_mod_write_word(STACK + 16u, PLACES);
    psx_mod_write_word(STACK + 20u, SIDES);
    psx_mod_write_word(GP + 2484u, DEPTHS);
    psx_mod_write_word(GP + 2904u, ALL_SIDES);
    for (uint32_t j = 0; j < n; j++) {
        const int z = Z[j] < 0 ? 0 : Z[j]; /* the GTE has no depth below 0 */
        psx_mod_write_word(DEPTHS + (SIDES - ALL_SIDES + j) * 16u + 8u, (uint32_t)z);
        psx_mod_write_half(PLACES + j * 4u, 100);
        psx_mod_write_byte(SIDES + j, (uint8_t)(0x14u | (z < 60 ? 8u : 0u)));
    }
    g_cpu.gpr[16] = n;
    call(0x80024EFCu);
    for (uint32_t j = 0; j < n; j++) {
        CHECK(psx_mod_read_byte(SIDES + j) == (0x14u | (Z[j] < near ? 8u : 0u)), "near mark of a corner");
    }
}
/* The game's own code around the hook: "x is negative" is in a register, then sltiu $v0, $v0, 385 decides the mark. */
static uint32_t split_mark(uint32_t at, int negative, int x) {
    g_cpu.gpr[2] = (uint32_t)x & 0xFFFFu;
    g_cpu.gpr[negative] = x < 0;
    call(at);
    return g_cpu.gpr[2] < 385u ? g_cpu.gpr[negative] : g_cpu.gpr[negative] + 1u;
}
static void split_corners(int m) {
    static const struct { uint32_t at; int negative; } T[10] = {
        {0x800281F4u, 7},  {0x800286DCu, 6},  {0x80028C38u, 6},  {0x800290ACu, 10}, {0x8002C7F0u, 10},
        {0x8002C9F4u, 10}, {0x8002CBC4u, 10}, {0x8002D500u, 10}, {0x8002D704u, 10}, {0x8002D8D4u, 10}};
    const int X[] = {-1024, -m - 1, -m, -1, 0, 200, 384, 384 + m, 385 + m, 1023};
    start(m > 0, m);
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            const uint32_t want = X[j] < -m ? 2u : X[j] > 384 + m ? 1u : 0u;
            CHECK(split_mark(T[i].at, T[i].negative, X[j]) == want, "mark of a new corner");
        }
        g_cpu.gpr[2] = 123;
        g_cpu.gpr[3] = 0x55; /* the marks for above, below and near */
        call(T[i].at);
        CHECK(g_cpu.gpr[3] == 0x55 && (m || g_cpu.gpr[2] == 123), "nothing else changes; at 4:3 nothing at all");
        int words = 0;
        for (int k = 0; k < g_hooks; k++) words += g_hook[k].a == T[i].at && g_hook[k].word == 0x2C420181u;
        CHECK(words == 1, "the instruction at the hook");
    }
}
static uint32_t cloud(uint32_t hook, int p, int q) {
    const uint32_t first = hook == 0x80020054u ? STACK + 16u : PLACES;
    const uint32_t second = hook == 0x80020054u ? STACK + 20u : SIDES;
    g_cpu.gpr[17] = PLACES;
    g_cpu.gpr[6] = SIDES;
    psx_mod_write_half(first, (uint16_t)p);
    psx_mod_write_half(second, (uint16_t)q);
    g_cpu.gpr[4] = 77;
    call(hook);
    return g_cpu.gpr[4];
}
static void sky(void) {
    static const uint32_t H[2] = {0x80020054u, 0x800200E8u};
    start(1, 64);
    g_cpu.gpr[4] = PLACES;
    call(0x80020300u);
    CHECK((int16_t)psx_mod_read_half(PLACES) == -64 && psx_mod_read_half(PLACES + 4u) == 448, "sky: upper corners");
    CHECK(psx_mod_read_half(PLACES + 8u) == 448 && (int16_t)psx_mod_read_half(PLACES + 12u) == -64, "lower corners");
    for (int i = 0; i < 2; i++) {
        CHECK(!cloud(H[i], -30, -60), "a cloud in the added part is drawn");
        CHECK(!cloud(H[i], 400, 448), "on the right too");
        CHECK(!cloud(H[i], 400, 900) && !cloud(H[i], 900, 400), "one corner in the added part is enough");
        CHECK(cloud(H[i], -65, -200) == 1, "farther left is left out");
        CHECK(cloud(H[i], 449, 900) == 1, "farther right is left out");
        CHECK(!cloud(H[i], -200, 900), "a cloud across the whole picture is drawn");
    }
    start(0, 0);
    CHECK(cloud(H[0], -30, -60) == 77 && cloud(H[1], -30, -60) == 77, "4:3 keeps the game's answer");
}
static int first(void) { return psx_mod_read_half(HILLS + 56u); }
static int last(void) { return psx_mod_read_half(HILLS + 58u); }
static void turn(int column) { /* the game works out its 22 columns, then the hook runs */
    psx_mod_write_half(HILLS + 56u, (uint16_t)column);
    psx_mod_write_half(HILLS + 58u, (uint16_t)((column + 21) % 96));
    call(0x800214ECu);
}
static void hills(void) {
    start(1, 64);
    psx_mod_write_half(HILLS + 26u, 5); /* hills 5 are in video memory */
    psx_mod_write_half(HILLS + 48u, 100);
    for (uint32_t i = 0; i < 96u; i++) psx_mod_write_byte(HILLS + 176u + i, 3);
    turn(1);
    CHECK((int16_t)psx_mod_read_half(HILLS + 26u) == -1, "a wider view loads the hills again");
    CHECK(first() == 1 && last() == 22, "until then 22 columns");
    psx_mod_write_half(HILLS + 26u, 5);
    call(0x80021628u);
    CHECK(first() == 95 && last() == 24, "two more columns on each side, around the ring");
    g_cpu.gpr[2] = 22;
    call(0x80021640u);
    CHECK(g_cpu.gpr[2] == 26, "26 columns to load");
    call(0x80021DB4u);
    CHECK(g_cpu.gpr[2] == 22, "26 drawn columns are enough");
    turn(80);
    CHECK(first() == 78 && last() == 7, "the next picture");
    CHECK(psx_mod_read_half(HILLS + 26u) == 5, "loads nothing again");
    call(0x80021628u);
    CHECK(first() == 78 && last() == 7, "other hills keep the same width");
    psx_mod_write_half(HILLS + 48u, 84); /* exactly full is too much */
    call(0x80021628u);
    CHECK(first() == 79 && last() == 6, "28 columns need more than 84 places");
    psx_mod_write_half(HILLS + 48u, 80); /* room for 26 columns, not for 28 */
    call(0x80021628u);
    CHECK(first() == 79 && last() == 6, "less room in video memory: one column");
    psx_mod_write_byte(HILLS + 176u + 40u, 30); /* one high place, not in view now */
    call(0x80021628u);
    CHECK(first() == 80 && last() == 5, "no room at the highest place: 22 columns");
    g_loaded();
    turn(10);
    CHECK((int16_t)psx_mod_read_half(HILLS + 26u) == -1, "after a savestate the hills load again");
    g_loaded();
    psx_mod_write_half(HILLS + 26u, (uint16_t)-1);
    turn(10);
    CHECK((int16_t)psx_mod_read_half(HILLS + 26u) == -1, "nothing shown yet stays nothing shown");
    start(1, 48); /* 6.3 degrees more: two columns */
    psx_mod_write_half(HILLS + 48u, 100);
    turn(10);
    call(0x80021628u);
    CHECK(first() == 8 && last() == 33, "a narrower wide picture rounds up");
    start(0, 0);
    psx_mod_write_half(HILLS + 26u, 5);
    psx_mod_write_half(HILLS + 48u, 100);
    turn(1);
    call(0x80021628u);
    g_cpu.gpr[2] = 22;
    call(0x80021640u);
    call(0x80021DB4u);
    CHECK(first() == 1 && last() == 22 && g_cpu.gpr[2] == 22, "4:3 changes nothing");
    CHECK(psx_mod_read_half(HILLS + 26u) == 5, "and loads nothing again");
}

static int status_is(const char* expected) {
    char reply[96];
    return debug("", reply, sizeof reply) == (int)strlen(expected) && !strcmp(reply, expected);
}

static void race_margin(void) {
    const char* empty = "{\"race\":0,\"margin\":0,\"hills_extra\":0,\"hills_wanted\":0}";
    char small[] = "xxxxx";
    start(1, 61);
    call(0x80021E08u);
    g_cpu.gpr[4] = PLACES;
    call(0x80020300u);
    CHECK((int16_t)psx_mod_read_half(PLACES) == -61 && psx_mod_read_half(PLACES + 4) == 445, "61px sky edges");
    g_cpu.gpr[5] = INT32_MAX;
    call(0x80030980u);
    CHECK(g_cpu.gpr[5] == 1629710909u, "positive x scales before narrowing");
    g_cpu.gpr[3] = (uint32_t)INT32_MIN;
    call(0x80030B44u);
    CHECK((int32_t)g_cpu.gpr[3] == -1629710910, "negative x truncates toward zero");
    psx_mod_write_half(HILLS + 48, 1);
    turn(0);
    call(0x80021628u);
    CHECK(first() == 94 && last() == 23, "zero costs allow two extra columns at 61px");
    CHECK(status_is("{\"race\":1,\"margin\":61,\"hills_extra\":2,\"hills_wanted\":2}"), "live race stats");
    CHECK(debug("", small, 4) == 3 && !strcmp(small, "{\"r") && small[4] == 'x', "bounded debug reply");
    CHECK(debug("", small, 1) == 0 && !small[0], "only room for terminator");
    CHECK(!debug("", NULL, 1) && !debug("", small, 0), "no writable reply");
    g_margin = 24;
    turn(0);
    CHECK(status_is("{\"race\":1,\"margin\":61,\"hills_extra\":0,\"hills_wanted\":1}"), "pending reload stats");
    g_margin = 61;
    turn(0);
    /* Only the 28-column window starting at 95 includes both peaks. */
    psx_mod_write_half(HILLS + 48, 2);
    psx_mod_write_byte(HILLS + 176 + 95, 1);
    psx_mod_write_byte(HILLS + 176 + 26, 1);
    call(0x80021628u);
    CHECK(first() == 95 && last() == 22, "last wrapped window exactly fills capacity");
    psx_mod_write_byte(HILLS + 176 + 95, 255);
    call(0x80021628u);
    CHECK(first() == 0 && last() == 21, "even stock exceeds capacity, add nothing");
    g_loaded();
    CHECK(status_is(empty), "load clears previous picture stats");
    call(0x80021628u);
    g_cpu.gpr[2] = 22;
    call(0x80021640u);
    CHECK(g_cpu.gpr[2] == 22, "resume before view calculation cannot request negative columns");
    call(0x80021E08u);
    g_reset();
    CHECK(status_is(empty), "reset clears the race margin");
    start(0, 61);
    call(0x80021E08u);
    CHECK(status_is(empty), "inactive sky cannot publish a wide race");
}

int main(void) {
    static const uint32_t words[][2] = {
        {0x80021E08u, 0}, {0x8003B7A0u, 0x3C04800Cu}, {0x80030980u, 0x00051080u}, {0x80030994u, 0x00023880u},
        {0x80030B44u, 0x00031080u},
        {0x80024EFCu, 0x8F8209C8u}, {0x80020300u, 0xA482000Eu}, {0x80020054u, 0xAFA40018u}, {0x800200E8u, 0xACA40000u},
        {0x800214ECu, 0x3C11800Cu}, {0x80021628u, 0x8F830A68u}, {0x80021640u, 0xA4620026u}, {0x80021DB4u, 0x28420016u}};
    const int n = (int)(sizeof words / sizeof words[0]);
    CHECK(g_hooks == n + 20 && debug && g_activate && g_reset && g_loaded, "all hooks are there");
    for (int i = 0; i < n; i++) {
        int ok = 0;
        for (int k = 0; k < g_hooks; k++) ok += g_hook[k].a == words[i][0] && g_hook[k].word == words[i][1];
        CHECK(ok == 1, "address and instruction of a hook");
    }
#ifdef BREAK_TEST
    extern int debug_flag_atomic(void);
    CHECK(debug_flag_atomic(), "debug thread must read an atomic race flag");
#endif
    scenes();
    road();
    corners(61);
    corners(64);
    corners(0);
    near_corners(61);
    near_corners(137);
    near_corners(0);
    split_corners(61);
    split_corners(137);
    split_corners(0);
    sky();
    hills();
    race_margin();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
