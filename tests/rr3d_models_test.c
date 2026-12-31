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
static PSXModFunctionEntryCallback g_matrix, g_depth, g_near, g_count, g_textures, g_places;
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
    if (a == 0x80021E08u) g_picture = f;
    if (a == 0x8002ECDCu) g_places = f;
    return id_ok(id);
}
int psx_mod_register_instruction_plugin(const char* id, uint32_t a, uint32_t word, PSXModFunctionEntryCallback f) {
    if (a == 0x80024910u && word == 0x8C420000u) g_matrix = f; /* lw $v0, 0($v0) */
    if (a == 0x800318F0u && word == 0x24420001u) g_depth = f;  /* addiu $v0, $v0, 1 */
    if (a == 0x80030F40u && word == 0x1040000Fu) g_near = f;     /* beq $v0, $zero: this part is too far */
    if (a == 0x80030F48u && word == 0x1040000Du) g_count = f;    /* beq $v0, $zero: enough detailed pieces */
    if (a == 0x8002ED3Cu && word == 0x10400017u) g_textures = f; /* beq $v0, $zero: enough pieces with textures */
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
    char reply[192];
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
    for (int i = 0; i < 4; i++) picture_of(64999);
    CHECK(tables_are_original(), "four pictures until the size counts again");
    picture_of(65000);
    CHECK(tables_are_original(), "not enough room yet");
    picture_of(102000);
    CHECK(is("\"retreats\":1") && is("\"reduced\":6"), "one retreat is counted once, and its pictures");
    picture_of(64999);
    CHECK(!tables_are_original() && is("\"full\":0") && is("\"pieces\":12"), "room again");
    for (int i = 0; i < 4; i++) picture_of(100001);
    CHECK(!tables_are_original(), "four pictures again");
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

/* ---- pieces of the road ---- */
#define PIECES 0x800D84D0u
#define LIST 0x80111460u
#define COUNT 0x800C1A30u
#define NONE 0xFFFFFFFFu
static uint32_t ask(PSXModFunctionEntryCallback hook, int reg, uint32_t value, uint32_t answer) {
    memset(&g_cpu, 0, sizeof g_cpu);
    g_cpu.gpr[2] = answer;
    g_cpu.gpr[reg] = value;
    hook(&g_cpu, 0);
    return g_cpu.gpr[2];
}
static void piece(uint32_t at, uint32_t place, uint32_t flags, uint32_t a, uint32_t b, uint32_t c) {
    const uint32_t p = PIECES + place * 128u;
    psx_mod_write_word(LIST + at * 4u, place);
    psx_mod_write_word(p + 52u, flags);
    psx_mod_write_word(p + 76u, a);
    psx_mod_write_word(p + 80u, b);
    psx_mod_write_word(p + 84u, c);
}
static uint32_t flags_of(uint32_t place) { return psx_mod_read_word(PIECES + place * 128u + 52u); }
static void street(void) {
    piece(0, 31, 0x0000BBB3u, 1, 2, NONE);
    piece(1, 0, 0x33333333u, 2, NONE, 3);
    psx_mod_write_word(LIST + 8u, NONE);
    piece(3, 7, 0x00001111u, 90, 91, 92);  /* coarse: needs no place */
    piece(4, 9, 0x00000030u, 4, 2, NONE);
    piece(5, 12, 0xF7777777u, 5, 6, NONE); /* one place is left, it needs two */
    piece(6, 3, 0x20000000u, 3, 7, NONE);  /* farther, but one place is enough */
    piece(7, 4, 0x00000003u, 10, NONE, NONE);
    piece(8, 5, 0x00000002u, NONE, NONE, NONE);
    piece(9, 6, 0x00000002u, 1, 4, 7);
    piece(10, 8, 0x00000333u, 1, 2, 8);
    piece(11, 10, 0x00000333u, 9, 9, 9);
    piece(12, 11, 0x00000333u, 9, 9, 9);   /* behind the end of the longest list */
    psx_mod_write_word(COUNT, 13);
}
static void road(void) {
    reset();
    picture();
    CHECK(ask(g_near, 3, 60000, 0) == 1 && ask(g_near, 3, 9599, 1) == 1, "detailed: every distance");
    for (uint32_t n = 0; n < 12u; n++) {
        CHECK(ask(g_count, 20, n, n < 3u) == 1, "detailed: every piece");
        CHECK(ask(g_textures, 18, n, n < 3u) == 1, "detailed: textures for every piece");
    }
    street();
    g_places(&g_cpu, 0);
    CHECK(flags_of(31) == 0x0000BBB3u && flags_of(0) == 0x33333333u, "the nearest pieces keep their places");
    CHECK(flags_of(7) == 0x00001111u, "a coarse piece takes no place");
    CHECK(flags_of(9) == 0x00000030u, "a shared texture takes one place");
    CHECK(flags_of(12) == 0xD5555555u, "no place for both textures: coarse, the other bits stay");
    CHECK(flags_of(3) == 0x20000000u, "the piece behind it gets the last place");
    CHECK(flags_of(4) == 0x00000001u, "no place left");
    CHECK(flags_of(5) == 2u && flags_of(6) == 2u, "no textures, or all of them there already");
    CHECK(flags_of(8) == 0x00000111u && flags_of(10) == 0x00000111u, "two more without a place");
    CHECK(flags_of(11) == 0x00000333u, "the list has twelve entries at most");
    CHECK(is("\"coarse\":4"), "counted for the debug command");
    street();
    psx_mod_write_word(COUNT, 5);
    g_places(&g_cpu, 0);
    CHECK(flags_of(12) == 0xF7777777u, "pieces behind the end of the list stay");
    street();
    psx_mod_write_word(LIST, 32); /* no such place: the data behind the table does not count */
    psx_mod_write_word(PIECES + 32u * 128u + 52u, 0x33333333u);
    psx_mod_write_word(PIECES + 32u * 128u + 76u, 77);
    g_places(&g_cpu, 0);
    CHECK(flags_of(12) == 0xF7777777u, "an entry outside the table is skipped");
    for (int full = 0; full < 2; full++) {
        reset();
        g_at = 0;
        picture();
        if (full) picture_of(100001);
        else debug("off", NULL, 0);
        CHECK(ask(g_near, 3, 9599, 1) == 1 && ask(g_near, 3, 9600, 0) == 0, "original: the distance of the game");
        for (uint32_t n = 0; n < 12u; n++) {
            CHECK(ask(g_count, 20, n, n < 3u) == (n < 3u), "original: three pieces");
            CHECK(ask(g_textures, 18, n, n < 3u) == (n < 3u), "original: textures for three pieces");
        }
        street();
        g_places(&g_cpu, 0);
        CHECK(flags_of(12) == 0xF7777777u && flags_of(4) == 3u, "original: the game gives out the places");
    }
}

/* Many pieces in view and a full memory: the farthest piece becomes coarse first. */
static int detailed_pieces(void) {
    psx_mod_write_word(COUNT, 6);
    int shown = 0;
    for (uint32_t n = 0; n < 6u; n++) {
        const int on = ask(g_count, 20, (uint32_t)shown, 1) == 1;
        piece(n, n, on ? 3u : 1u, 1, NONE, NONE);
        shown += on;
    }
    g_places(&g_cpu, 0);
    return shown;
}
static int after(uint32_t bytes, int pictures) {
    int n = 0;
    while (pictures--) { picture_of(bytes); n = detailed_pieces(); }
    return n;
}
static void step_by_step(void) {
    reset();
    g_at = 0;
    picture_of(0);
    CHECK(after(90000, 1) == 6, "six pieces");
    CHECK(after(100001, 1) == 5 && is("\"pieces\":5"), "nearly full: the farthest piece first");
    CHECK(after(100001, 4) == 5, "four pictures until the size counts again");
    CHECK(after(100001, 1) == 4 && after(100001, 5) == 3 && !tables_are_original(), "down to three");
    CHECK(after(100001, 5) == 3 && tables_are_original() && is("\"retreats\":4"), "then the limits of the game");
    CHECK(ask(g_near, 3, 9600, 0) == 0, "with its distance");
    (void)after(84999, 9);
    CHECK(is("\"full\":1") && is("\"pieces\":3"), "no piece comes back before the models");
    CHECK(after(64999, 5) == 3 && !tables_are_original() && is("\"pieces\":3"), "room: the models first");
    CHECK(after(85000, 9) == 3, "85,000 bytes are no room for a piece");
    CHECK(after(84999, 1) == 4 && after(84999, 4) == 4 && after(84999, 1) == 5, "then one piece after the other");
    CHECK(after(84999, 100) == 6 && is("\"pieces\":12"), "up to the whole list");
    (void)after(100001, 1);
    g_loaded();
    CHECK(detailed_pieces() == 6, "a savestate starts anew");
    debug("off", NULL, 0);
    CHECK(detailed_pieces() == 3, "original: three pieces");
}

int main(void) {
    CHECK(g_named == 11, "eleven registrations under the right names");
    CHECK(g_picture && g_places && g_matrix && g_depth && g_near && g_count && g_textures, "every place in the game");
    if (!g_picture || !g_places || !g_matrix || !g_depth || !g_near || !g_count || !g_textures) return 1;
    versions();
    far_cars();
    option();
    road();
    memory();
    step_by_step();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
