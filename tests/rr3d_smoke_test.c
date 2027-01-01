/* A synthetic list of drawing packets and the registered hooks of the soft smoke. No disc data.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_smoke_test.c src/rr3d_smoke.c -o build-win/rr3d_smoke_test.exe */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "rr3d_geometry.h"

#define PICTURE 0x80180000u
#define POOL 0x80110000u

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
static int g_on = 1, g_named, g_count;
static uint32_t g_next = POOL, g_tags[64];
static uint8_t g_command[64]; /* of the packet at POOL + 40 * n */
static int g_tagged;
int rr3d_geometry_on(void) { return g_on; }
uint32_t psx_mod_read_word(uint32_t a) {
    CHECK(a == 0x800C22A8u || a == PICTURE + 0x21758u, "only the packet pointer is read");
    return a == 0x800C22A8u ? PICTURE : g_next;
}
uint8_t psx_mod_read_byte(uint32_t a) {
    CHECK(a >= POOL && a < POOL + 64u * 40u && (a - POOL) % 40u == 7u, "only the command of a packet is read");
    return g_command[(a - POOL) / 40u];
}
void psx_mod_tag_soft_primitive(uint32_t primitive, int is_soft) {
    CHECK(is_soft == 1, "packets are only marked");
    if (g_tagged < 64) g_tags[g_tagged] = primitive;
    g_tagged++;
}
static PSXModFunctionEntryCallback g_puff, g_done;
static PSXModActivationCallback g_loaded;
static int id_ok(const char* id) { g_count++; return !strcmp(id, "rr3d.geometry"); }
int psx_mod_register_savestate_plugin(const char* id, PSXModActivationCallback f) {
    g_loaded = f;
    return g_named += id_ok(id);
}
int psx_mod_register_function_entry_plugin(const char* id, uint32_t a, PSXModFunctionEntryCallback f) {
    g_puff = f;
    return g_named += id_ok(id) && a == 0x800332B0u;
}
int psx_mod_register_instruction_plugin(const char* id, uint32_t a, uint32_t word, PSXModFunctionEntryCallback f) {
    /* lw v0,16(sp): op 35, base 29, rt 2 */
    g_done = f;
    return g_named += id_ok(id) && a == 0x80033D40u && word == (35u << 26 | 29u << 21 | 2u << 16 | 16u);
}

static struct CPUState g_cpu;
/* A puff of this many bytes of packets; returns how many were marked. */
static int puff(uint32_t bytes) {
    g_tagged = 0;
    g_puff(&g_cpu, 0x800332B0u);
    g_next += bytes;
    g_done(&g_cpu, 0x80033D40u);
    return g_tagged;
}

int main(void) {
    CHECK(g_named == 3 && g_count == 3, "three hooks in the package of Steady Geometry");
    memset(g_command, 0x2F, sizeof g_command);
    g_next = POOL + 80u;
    CHECK(puff(80u) == 2 && g_tags[0] == POOL + 80u && g_tags[1] == POOL + 120u, "both quads of a puff, no other");
    CHECK(puff(0u) == 0, "a puff out of view has no packet");
    g_tagged = 0;
    g_next += 40u;
    g_done(&g_cpu, 0x80033D40u);
    CHECK(g_tagged == 0, "packets outside of a puff stay as they are");
    g_next = POOL;
    g_command[1] = 0x28; /* no picture */
    CHECK(puff(120u) == 2 && g_tags[1] == POOL + 80u, "a quad without a picture is left out");
    g_command[1] = 0x2C;
    g_next = POOL;
    CHECK(puff(16u * 40u) == 16, "the largest puff");
    g_next = POOL;
    CHECK(puff(17u * 40u) == 0, "more packets than a puff has: none of them");
    g_next = POOL + 400u;
    CHECK(puff((uint32_t)-400) == 0, "the pointer went back: none");
    g_next = POOL;
    CHECK(puff(60u) == 0, "other sizes of packets: none");
    g_next = POOL;
    g_on = 0;
    CHECK(puff(80u) == 0, "original: no mark");
    g_on = 1;
    g_next = POOL;
    g_tagged = 0;
    g_puff(&g_cpu, 0x800332B0u);
    g_loaded(); /* a savestate from the middle of another puff */
    g_next += 40u;
    g_done(&g_cpu, 0x80033D40u);
    CHECK(g_tagged == 0, "nothing is left over after a savestate");
    printf("rr3d_smoke_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
