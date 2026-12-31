/* A synthetic processor calls the registered hooks of the steady drawing order. The test repeats the game's own sum
 * after the hook and looks at the step each face gets. No disc data.
 *   clang -std=c11 -O1 -Wall -Wextra -Werror -Ipsxrecomp/runtime/include -Isrc \
 *         tests/rr3d_sort_test.c src/rr3d_sort.c -o build-win/rr3d_sort_test.exe */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"
#include "rr3d_geometry.h"

#define BIKE(n) (0x800C5F28u + (n) * 0x4ACu)
#define RIDER(n) (0x800CB348u + (n) * 0x26Cu)
#define MODEL 0x801A4000u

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
static int32_t g_base, g_shift = 3;
static int g_on = 1, g_named, g_count;
int rr3d_geometry_on(void) { return g_on; }
uint32_t psx_mod_read_word(uint32_t a) {
    CHECK(a == 0x800C21B4u || a == 0x800C22E0u, "only the scale of the steps is read");
    return (uint32_t)(a == 0x800C21B4u ? g_base : g_shift);
}
typedef void (*Hook)(struct CPUState*, uint32_t);
static Hook g_picture, g_face;
int psx_mod_register_function_entry_plugin(const char* id, uint32_t a, Hook f) {
    g_named += !strcmp(id, "rr3d.geometry") && a == 0x80021E08u;
    g_picture = f;
    return ++g_count;
}
int psx_mod_register_instruction_plugin(const char* id, uint32_t a, uint32_t word, Hook f) {
    /* srav a0,v1,t6: special, rs = 14, rt = 3, rd = 4, function 7 */
    g_named += !strcmp(id, "rr3d.geometry") && a == 0x80031A2Cu && word == (14u << 21 | 3u << 16 | 4u << 11 | 7u);
    g_face = f;
    return ++g_count;
}

static struct CPUState g_cpu;
static int g_shift_of_depth = 5; /* 5 = the finest models, 1 = all others */

/* The step the game uses for a face at this depth, in an object whose middle is at another depth. */
static int step(uint32_t object, uint32_t face, double depth, double middle) {
    struct CPUState before;
    const int32_t sum = (int32_t)(depth * (1 << g_shift_of_depth));
    for (uint32_t i = 0; i < 32; i++) g_cpu.gpr[i] = 0x01010101u * i;
    g_cpu.gpr[3] = (uint32_t)sum;
    g_cpu.gpr[14] = (uint32_t)g_shift_of_depth;
    g_cpu.gpr[18] = MODEL + 20u * face;
    g_cpu.gpr[23] = object;
    g_cpu.gte_ctrl[7] = (uint32_t)(int32_t)(middle * (1 << g_shift_of_depth) / 2);
    before = g_cpu;
    g_face(&g_cpu, 0x80031A2Cu);
    const int32_t now = (int32_t)g_cpu.gpr[3];
    g_cpu.gpr[3] = before.gpr[3];
    CHECK(!memcmp(&g_cpu, &before, sizeof before), "only v1 may change");
    return ((now >> g_shift_of_depth) - g_base) >> g_shift;
}
static void picture(void) { g_picture(&g_cpu, 0x80021E08u); }

/* A bike rolls away slowly, with a base that moves as well. The order of its faces must not change. */
static void together(void) {
    for (int fine = 0; fine < 2; fine++) {
        g_shift_of_depth = fine ? 5 : 1;
        int first[40] = {0}, plain_changes = 0, plain[40] = {0};
        for (int t = 0; t < 60; t++) {
            const double middle = 230 + t * 0.5;
            g_base = 40 - t * 3;
            picture();
            for (int i = 0; i < 40; i++) {
                const double depth = middle - 60 + i * 3;
                const int s = step(i < 20 ? BIKE(3) : RIDER(3), (uint32_t)i, depth, i < 20 ? middle : middle + 17);
                const int base = (int)((middle - g_base) / 8 + 0.5);
                const int game = ((int)depth - g_base) >> 3;
                CHECK(s - game <= 1 && game - s <= 1, "at most one step from the place the game chose");
                if (t) CHECK(s - base == first[i], "same place in the bike in every picture");
                if (t) plain_changes += game - base != plain[i];
                first[i] = s - base;
                plain[i] = game - base;
                if (i) CHECK(first[i] >= first[i - 1], "near stays in front of far");
            }
        }
        CHECK(plain_changes > 100, "the game itself does change the order");
    }
    g_shift_of_depth = 5;
    g_base = 0;
}
/* A face stays in its step until it has left it by half a step. */
static void leaving(void) {
    const double middle = 400; /* step 50; the first face at 404 is the middle of step 50 */
    picture();
    CHECK(step(BIKE(0), 1, 404, middle) == 50, "middle of a step");
    picture();
    CHECK(step(BIKE(0), 1, 411.5, middle) == 50, "3.5 units too far: stays");
    picture();
    CHECK(step(BIKE(0), 1, 412.5, middle) == 51, "4.5 units too far: leaves");
    picture();
    CHECK(step(BIKE(0), 1, 404.5, middle) == 51, "back by a little: stays");
    picture();
    CHECK(step(BIKE(0), 1, 403.5, middle) == 50, "back by more: leaves");
    picture();
    CHECK(step(BIKE(0), 1, 440, middle) == 55, "a jump goes to the right step at once");
    picture();
    CHECK(step(BIKE(0), 1, 443.9, middle) == 55, "and it stays there");
    picture();
    CHECK(step(BIKE(0), 2, 450.0, middle) == 56, "another face starts anew");
    picture();
    CHECK(step(BIKE(0), 1, 449.0, middle) == 56, "and so does the first one");
    picture();
    picture();
    CHECK(step(BIKE(0), 1, 447.5, middle) == 55, "not drawn in the last picture: starts anew");
    picture();
    CHECK(step(BIKE(0), 1, 449.0, middle) == 55, "drawn in the last picture: stays");
    picture();
    CHECK(step(BIKE(1), 1, 449.0, middle) == 56, "every bike has its own faces");
    CHECK(step(RIDER(0), 1, 449.0, middle) == 56, "and every rider");
}
/* The rider follows the middle of the own bike, or its own if that bike is not drawn. */
static void middles(void) {
    picture();
    CHECK(step(BIKE(5), 1, 404, 401) == 50, "middle at 401: step 50");
    CHECK(step(BIKE(5), 2, 404, 999) == 50, "the first part of the model counts, not the later ones");
    CHECK(step(RIDER(5), 1, 408, 403) == 50, "the rider uses 401 as well");
    CHECK(step(RIDER(6), 1, 408, 405) == 51, "a rider without a bike uses 405");
    picture();
    CHECK(step(RIDER(17), 1, 407, 405) == 51, "the last rider");
    CHECK(step(BIKE(17), 1, 407, 405) == 51, "the last bike");
}
static void scale(void) {
    picture();
    g_shift = 6;
    g_base = 1000;
    g_shift_of_depth = 1;
    CHECK(step(BIKE(7), 1, 5020, 5000) == 63, "deep steps far away");
    g_shift = 3;
    g_base = 0;
    g_shift_of_depth = 5;
    picture();
    CHECK(step(BIKE(7), 1, -21, -4) == -3, "behind the camera: below step 0, the game corrects that");
}
/* What must stay as the game has it. */
static void others(void) {
    static const uint32_t OTHER[] = {0x800B510Cu, BIKE(0) - 4, BIKE(18), RIDER(0) - 4, RIDER(18), 0x800D21D8u};
    picture();
    for (unsigned i = 0; i < sizeof OTHER / sizeof OTHER[0]; i++)
        for (int d = 300; d < 332; d++) CHECK(step(OTHER[i], 1, d, 301) == d >> 3, "other objects");
    g_on = 0;
    for (int d = 300; d < 332; d++) CHECK(step(BIKE(9), 1, d, 301) == d >> 3, "original geometry");
    g_on = 1;
    picture();
    int moved = 0;
    for (int i = 0; i < 300; i++) {
        const int s = step(BIKE(9), (uint32_t)i, 303, 301); /* the game: step 37 */
        moved += s == 38;
        CHECK(i < 256 || s == 37, "more faces than there is room for");
    }
    CHECK(moved == 256, "the first 256 faces are sorted");
    CHECK(step(BIKE(10), 0, 308, 305) == 38, "the next bike is not touched by that");
}

int main(void) {
    CHECK(g_named == 2 && g_count == 2, "both hooks under the right name");
    together();
    leaving();
    middles();
    scale();
    others();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures != 0;
}
