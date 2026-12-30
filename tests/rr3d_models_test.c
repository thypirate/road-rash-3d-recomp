/* A synthetic race calls the registered hooks of the distant models plugin on 2 MB of RAM. The choice of a version is
 * written out again here from the game's rules, so a wrong limit in the plugin fails a check. No disc data is used.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_models_test.c src/rr3d_models.c -o build-win/rr3d_models_test.exe */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define BIKES 0x800B5124u
#define RIDERS 0x800B5144u
#define PEOPLE 0x800B5164u
#define CARS 0x800B510Cu
#define STRUCTURE 0x800EC7B8u
#define RING 0x000EC8CCu
#define RING_SIZE 103948u
#define NOT_IN_VIEW 0x7FFFFFFF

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
static int g_writes, g_original, g_forced = -1;
uint32_t psx_mod_read_word(uint32_t a) { uint32_t v; memcpy(&v, g_ram + (a & 0x1FFFFFu), 4); return v; }
void psx_mod_write_word(uint32_t a, uint32_t v) { memcpy(g_ram + (a & 0x1FFFFFu), &v, 4); g_writes++; }
uint16_t psx_mod_read_half(uint32_t a) { uint16_t v; memcpy(&v, g_ram + (a & 0x1FFFFFu), 2); return v; }
void psx_mod_write_half(uint32_t a, uint16_t v) { memcpy(g_ram + (a & 0x1FFFFFu), &v, 2); }
int psx_mod_option_is(const char* id, const char* v) {
    return !strcmp(id, "distant_models") && !strcmp(v, "original") && g_original;
}
int psx_mod_option_bool(int choice, const char* env) {
    return (env && !strcmp(env, "RR3D_MODELS")) && g_forced >= 0 ? g_forced : choice;
}
static PSXModCommandFn debug;
static PSXModActivationCallback g_activate, g_loaded;
static PSXModOptionChangedCallback g_changed;
static PSXModFunctionEntryCallback g_picture;
static uint32_t g_address;
static PSXModFunctionEntryCallback g_matrix, g_depth;
static int g_named; /* the plugin registers itself before main */
static int id_ok(const char* id) { return !strcmp(id, "rr3d.models") && ++g_named; }
int psx_mod_register_command(const char* n, PSXModCommandFn f) {
    debug = f;
    return !strcmp(n, "rr3d_models") && ++g_named;
}
int psx_mod_register_activation_plugin(const char* id, PSXModActivationCallback f) { g_activate = f; return id_ok(id); }
int psx_mod_register_savestate_plugin(const char* id, PSXModActivationCallback f) { g_loaded = f; return id_ok(id); }
int psx_mod_register_option_changed_plugin(const char* id, PSXModOptionChangedCallback f) {
    g_changed = f;
    return id_ok(id);
}
int psx_mod_register_function_entry_plugin(const char* id, uint32_t a, PSXModFunctionEntryCallback f) {
    g_address = a;
    g_picture = f;
    return id_ok(id);
}
int psx_mod_register_instruction_plugin(const char* id, uint32_t a, uint32_t word, PSXModFunctionEntryCallback f) {
    if (a == 0x80024910u && word == 0x8C420000u) g_matrix = f; /* lw $v0, 0($v0) */
    if (a == 0x800318F0u && word == 0x24420001u) g_depth = f;  /* addiu $v0, $v0, 1 */
    return id_ok(id);
}

/* ---- the game ---- */
#define KINDS 4
static const int32_t GAME[KINDS][8] = {
    {512, -0x7FFFFFFF, 768, 448, 960, 704, 0x7FFFFFFF, 832},
    {384, -0x7FFFFFFF, 768, 256, 1280, 640, 0x7FFFFFFF, 1088},
    {1088, -0x7FFFFFFF, 1472, 960, 0x7FFFFFFF, 1344, 131071, 131071}, /* six limits, then other data */
    {1792, -0x7FFFFFFF, 5760, 1600, 0x7FFFFFFF, 5632, 512, -0x7FFFFFFF}, /* six limits, then the table of the bikes */
};
static const uint32_t TABLE[KINDS] = {BIKES, RIDERS, PEOPLE, CARS};
static const int VERSIONS[KINDS] = {4, 4, 3, 3};

static int32_t limit(uint32_t table, int i) { return (int32_t)psx_mod_read_word(table + (uint32_t)i * 4u); }
/* 0x80024A80: the next version of an object. -1 = the search left the table. */
static int next_version(int kind, int version, int32_t distance) {
    const uint32_t t = TABLE[kind];
    int k = version;
    if (k < VERSIONS[kind] - 1 && limit(t, k * 2) < distance) {
        do k++; while (k < VERSIONS[kind] && limit(t, k * 2) < distance);
        return k < VERSIONS[kind] ? k : -1;
    }
    if (k && distance < limit(t, k * 2 + 1)) do k--; while (k > 0 && distance < limit(t, k * 2 + 1));
    return k;
}
static void free_at(uint32_t offset) { psx_mod_write_word(STRUCTURE + 0x20000u + 5976u, RING + offset % RING_SIZE); }
static void reset(void) {
    memset(g_ram, 0x5A, sizeof g_ram);
    for (int k = KINDS - 1; k >= 0; k--) memcpy(g_ram + (TABLE[k] & 0x1FFFFFu), GAME[k], sizeof GAME[k]);
    psx_mod_write_word(0x800C22A8u, STRUCTURE);
    free_at(0);
    g_original = 0;
    g_forced = -1;
    g_activate();
}
static struct CPUState g_cpu;
static void picture(void) { g_picture(&g_cpu, 0x80021E08u); }
static uint32_t g_at;
static void picture_of(uint32_t bytes) { free_at(g_at += bytes); picture(); }
static int tables_are_original(void) {
    for (int k = 0; k < KINDS; k++) if (memcmp(g_ram + (TABLE[k] & 0x1FFFFFu), GAME[k], sizeof GAME[k])) return 0;
    return 1;
}
static int is(const char* text) {
    char reply[128];
    debug("", reply, sizeof reply);
    return strstr(reply, text) != NULL;
}

static void versions(void) {
    static const struct { int kind; int32_t distance; int from_near, from_far; } WANT[] = {
        {0, 0, 0, 0},       {0, 1439, 0, 0},    {0, 1440, 0, 1},    {0, 1536, 0, 1},    {0, 1537, 1, 1},
        {0, 1951, 1, 1},    {0, 1952, 1, 2},    {0, 2048, 1, 2},    {0, 2049, 2, 2},    {0, 3403, 2, 2},
        {0, 3404, 2, 3},    {0, 3500, 2, 3},    {0, 3501, 3, 3},    {0, 7680, 3, 3},
        {1, 0, 0, 0},       {1, 1439, 0, 0},    {1, 1440, 0, 2},    {1, 1536, 0, 2},    {1, 1537, 2, 2},
        {1, 3403, 2, 2},    {1, 3404, 2, 3},    {1, 3500, 2, 3},    {1, 3501, 3, 3},    {1, 7680, 3, 3},
        {2, 0, 0, 0},       {2, 1439, 0, 0},    {2, 1440, 0, 1},    {2, 1536, 0, 1},
        {2, 1537, 1, 1},    {2, 3403, 1, 1},    {2, 3404, 1, 2},    {2, 3500, 1, 2},    {2, 3501, 2, 2},
        {2, 7680, 2, 2},    {3, 0, 0, 0},       {3, 1793, 0, 0},    {3, 5761, 0, 0},    {3, 20000, 0, 0},
    };
    reset();
    picture();
    for (size_t i = 0; i < sizeof WANT / sizeof WANT[0]; i++) {
        const int last = VERSIONS[WANT[i].kind] - 1;
        CHECK(next_version(WANT[i].kind, 0, WANT[i].distance) == WANT[i].from_near, "version, going away");
        CHECK(next_version(WANT[i].kind, last, WANT[i].distance) == WANT[i].from_far, "version, coming nearer");
    }
    for (int k = 0; k < KINDS; k++)
        for (int v = 0; v < VERSIONS[k]; v++) {
            CHECK(next_version(k, v, NOT_IN_VIEW) == (k == 3 && !v ? 0 : VERSIONS[k] - 1),
                  "not in view: the coarsest version, only cars keep the finest");
            for (int32_t d = 0; d < 9000; d += 7) {
                const int n = next_version(k, v, d), again = n < 0 ? -1 : next_version(k, n, d);
                if (n < 0 || (again != n && k != 3)) CHECK(0, "stays in the table and does not flicker");
                if (k == 3 && next_version(k, again, d) != 0) CHECK(0, "every car gets the finest version");
                if (d > 2000 && k != 3 && (n == 0 || (k == 1 && n == 1)))
                    CHECK(0, "fine coordinates only up to 2,000 units");
            }
        }
    CHECK(limit(PEOPLE, 6) == 131071 && limit(PEOPLE, 7) == 131071, "the data after the last table stays");
    CHECK(limit(CARS, 2) == 5760, "the size of a far car comes from this number");
}
/* A far car: the same place in the picture, but no number above the range of the console's calculation. */
#define OBJECT 0x800CDEF8u
#define MODEL 0x801C39F8u
#define MATRIX 0x80100064u
static const int16_t TURN[9] = {-1503, 0, 3810, 841, 3290, 331, -3674, 1086, -1450};
static const int32_t PLACE[3] = {-1321 * 16, -329 * 16, 9000 * 16};
static uint32_t draw(uint32_t type, int32_t distance, uint32_t flags) {
    psx_mod_write_word(OBJECT, MODEL);
    psx_mod_write_word(OBJECT + 0x30u, (uint32_t)distance);
    psx_mod_write_word(MODEL + 12u, flags << 16 | 0x0151u);
    for (uint32_t i = 0; i < 9u; i++) psx_mod_write_half(MATRIX + i * 2u, (uint16_t)TURN[i]);
    psx_mod_write_half(MATRIX + 18u, 0x1234u);
    for (uint32_t i = 0; i < 3u; i++) psx_mod_write_word(MATRIX + 20u + i * 4u, (uint32_t)PLACE[i]);
    psx_mod_write_word(MATRIX + 32u, 0x56789ABCu);
    g_cpu.gpr[17] = OBJECT;
    g_cpu.gpr[19] = type;
    g_cpu.gpr[4] = MATRIX;
    g_matrix(&g_cpu, 0x80024910u);
    g_cpu.gpr[2] = flags >> 12;
    g_depth(&g_cpu, 0x800318F0u);
    return g_cpu.gpr[2];
}
static int unchanged(void) {
    return !memcmp(g_ram + (MATRIX & 0x1FFFFFu), TURN, sizeof TURN) &&
           !memcmp(g_ram + ((MATRIX + 20u) & 0x1FFFFFu), PLACE, sizeof PLACE);
}
static void far_cars(void) {
    reset();
    CHECK(draw(3, 9000, 0x4018) == 0, "far car: depth without the factor");
    for (uint32_t i = 0; i < 9u; i++) {
        const int now = (int16_t)psx_mod_read_half(MATRIX + i * 2u) * 16, off = now - TURN[i];
        CHECK(off >= -8 && off <= 8, "far car: matrix 16 times smaller, rounded");
    }
    for (uint32_t i = 0; i < 3u; i++)
        CHECK((int32_t)psx_mod_read_word(MATRIX + 20u + i * 4u) * 16 == PLACE[i], "far car: place 16 times smaller");
    CHECK(psx_mod_read_half(MATRIX + 18u) == 0x1234u && psx_mod_read_word(MATRIX + 32u) == 0x56789ABCu, "nothing else");
    CHECK(draw(3, 1537, 0x4018) == 0, "from 1,537 units");
    CHECK(draw(3, 1536, 0x4018) == 4 && unchanged(), "a near car stays as in the game");
    CHECK(draw(3, 9000, 0x0018) == 0 && unchanged(), "a plain version stays");
    (void)draw(3, 9000, 0x4018);
    CHECK(draw(2, 9000, 0x4110) == 4 && unchanged(), "a bike after a far car stays");
    (void)draw(3, 9000, 0x4018);
    g_loaded();
    g_cpu.gpr[2] = 4;
    g_depth(&g_cpu, 0x800318F0u);
    CHECK(g_cpu.gpr[2] == 4, "a savestate forgets the far car");
    debug("off", NULL, 0);
    CHECK(draw(3, 1700, 0x4018) == 4 && unchanged(), "original draws as the game does");
}
static void option(void) {
    reset();
    CHECK(g_address == 0x80021E08u, "hook address");
    picture();
    CHECK(!tables_are_original(), "detailed is the default");
    g_writes = 0;
    picture();
    CHECK(!g_writes, "no writes when nothing changes");
    g_original = 1;
    CHECK(g_changed("distant_models", "original"), "the menu may change the option");
    CHECK(!tables_are_original(), "a change waits for the next picture");
    picture();
    CHECK(tables_are_original(), "original has the limits of the game");
    g_original = 0;
    g_changed("distant_models", "detailed");
    picture();
    CHECK(!tables_are_original(), "detailed again");
    g_original = 1; /* a savestate made with the other choice */
    g_activate();
    g_loaded();
    picture();
    CHECK(tables_are_original(), "a savestate with detailed limits gets the original ones");
    g_forced = 1;
    g_activate();
    picture();
    CHECK(!tables_are_original(), "RR3D_MODELS overrides the option");
    debug("off", NULL, 0);
    picture();
    CHECK(tables_are_original(), "debug command off");
    debug("on", NULL, 0);
    picture();
    CHECK(!tables_are_original() && is("\"detailed\":1"), "debug command on");
}
static void memory(void) {
    reset();
    g_at = 5000;
    picture_of(0);
    for (int i = 0; i < 40; i++) {
        picture_of(90000); /* goes round the ring many times */
        if (tables_are_original()) CHECK(0, "90,000 bytes are fine");
    }
    CHECK(is("\"most\":90000,\"retreats\":0"), "size of a picture across the end of the ring");
    picture_of(100000);
    CHECK(!tables_are_original(), "100,000 bytes are the limit");
    picture_of(100001);
    CHECK(tables_are_original() && is("\"full\":1") && is("\"retreats\":1"), "nearly full: limits of the game");
    picture_of(70000);
    CHECK(tables_are_original(), "not enough room yet");
    picture_of(102000);
    CHECK(is("\"retreats\":1"), "one retreat is counted once");
    picture_of(69999);
    CHECK(!tables_are_original() && is("\"full\":0"), "room again");
    picture_of(103948); /* the same address again: nothing or a whole ring, and nothing is the likely one */
    CHECK(!tables_are_original(), "no bytes");
    picture_of(101000);
    CHECK(tables_are_original(), "full again");
    g_loaded();
    picture_of(101000);
    CHECK(!tables_are_original(), "a savestate starts anew: no size from the memory before");
    psx_mod_write_word(STRUCTURE + 0x20000u + 5976u, 0x00010000u);
    picture();
    CHECK(!tables_are_original(), "an address outside the ring is no size");
}

int main(void) {
    CHECK(g_named == 7, "seven registrations under the right names");
    CHECK(g_matrix && g_depth, "both places in the drawing code, with their instructions");
    if (!g_matrix || !g_depth) return 1;
    versions();
    far_cars();
    option();
    memory();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
