/* Road Rash 3D: Distant Models (rr3d.enhancement.distant-models).
 *
 * Bikes, riders and people on foot have three or four versions of their model. All versions are always in memory. The
 * game compares the distance of an object with a table of limits and takes a coarser version early: the coarsest bike
 * from about 16 m, the coarsest rider from about 21 m. "Detailed" writes other limits into three of these tables.
 *
 * The finest versions cannot be used everywhere: their coordinates are 16 times finer, and beyond about 2,000 units the
 * calculation overflows. The game then draws riders in the sky and stops. So the finest version is used up to 1,536
 * units (25 m), then the best version with plain coordinates up to 3,500 units (57 m), then the coarsest, as in the
 * game: that far away the better one is hard to see and takes nearly half of the extra time.
 *
 * Traffic cars are different: their finest version has only 39 faces, the coarsest is a flat picture of 2. They keep
 * the finest one at every distance. So that nothing overflows, a far car is drawn with a matrix and a position that are
 * 16 times smaller: the picture is the same, and the lost accuracy is far below a pixel at that distance.
 *
 * More faces need more drawing memory, a ring of 103,948 bytes. When one picture comes close to that, the limits of the
 * game come back until there is room again. This is drawing only: the race does not use the tables. */
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cpu_state.h"
#include "mod_plugins.h"

#define ID "rr3d.models"

#define FINEST_TO 1536
#define SECOND_BIKE_TO 2048 /* 34 m; the second bike has 103 faces, the third 21 */
#define BETTER_TO 3500 /* 57 m */
#define GAP 96 /* back to the finer version this much nearer, so nothing flickers at a limit */
#define NO_LIMIT 0x7FFFFFFF /* not less: an object that is not in view has this distance */
#define NEVER (-NO_LIMIT)

/* Pairs for each version: coarser when farther than the first number, finer when nearer than the second. */
#define TABLE_WORDS 8u
static const struct {
    uint32_t at, words;
    int32_t game[TABLE_WORDS], detailed[TABLE_WORDS];
} TABLES[] = {
    /* bikes */
    {0x800B5124u, 8u, {512, NEVER, 768, 448, 960, 704, NO_LIMIT, 832},
     {FINEST_TO, NEVER, SECOND_BIKE_TO, FINEST_TO - GAP, BETTER_TO, SECOND_BIKE_TO - GAP, NO_LIMIT, BETTER_TO - GAP}},
    /* riders: the second version has fine coordinates too, so it is skipped */
    {0x800B5144u, 8u, {384, NEVER, 768, 256, 1280, 640, NO_LIMIT, 1088},
     {FINEST_TO, NEVER, FINEST_TO, FINEST_TO - GAP, BETTER_TO, FINEST_TO - GAP, NO_LIMIT, BETTER_TO - GAP}},
    /* traffic cars: the game also calculates a size from the third number, so that one stays */
    {0x800B510Cu, 6u, {1792, NEVER, 5760, 1600, NO_LIMIT, 5632}, {NO_LIMIT, NEVER, 5760, NO_LIMIT, NO_LIMIT, NO_LIMIT}},
    /* people on foot */
    {0x800B5164u, 6u, {1088, NEVER, 1472, 960, NO_LIMIT, 1344},
     {FINEST_TO, NEVER, BETTER_TO, FINEST_TO - GAP, NO_LIMIT, BETTER_TO - GAP}},
};

/* The drawing memory: a ring. The address of its first free byte is in a structure behind a pointer. */
#define DRAWING_POINTER 0x800C22A8u
#define DRAWING_FREE 0x21758u
#define RING_BYTES 103948u
#define FULL_FROM 100000u /* bytes in one picture; one that does not fit is drawn in two parts, in the wrong order */
#define ROOM_BELOW 70000u /* lower by more than the detailed versions add, so the limits do not flip to and fro */

static atomic_int s_want;             /* the option; the debug server and the menu change it on another thread */
static atomic_int s_full;             /* the drawing memory is nearly full: use the limits of the game */
static atomic_uint s_most, s_retreats; /* for the debug command */
static uint32_t s_free_before;        /* first free byte at the picture before; 0 = unknown */

static void measure(void) {
    const uint32_t at = psx_mod_read_word(psx_mod_read_word(DRAWING_POINTER) + DRAWING_FREE);
    const uint32_t before = s_free_before;
    s_free_before = at;
    const uint32_t used = at >= before ? at - before : at + RING_BYTES - before;
    if (used > RING_BYTES) return; /* the picture before is unknown (0) */
    if (used > s_most) s_most = used;
    if (used > FULL_FROM && !s_full) { s_full = 1; s_retreats++; }
    else if (used < ROOM_BELOW) s_full = 0;
}
/* 0x80021E08, the sky: the first thing a race picture draws. A savestate can hold the limits of the other choice, so
 * both choices write their limits. */
static void race_picture(struct CPUState* cpu, uint32_t a) {
    (void)cpu; (void)a;
    measure();
    const int detailed = s_want && !s_full;
    for (size_t k = 0; k < sizeof TABLES / sizeof TABLES[0]; k++) {
        const int32_t* limits = detailed ? TABLES[k].detailed : TABLES[k].game;
        for (uint32_t i = 0; i < TABLES[k].words; i++) {
            const uint32_t at = TABLES[k].at + i * 4u, v = (uint32_t)limits[i];
            if (psx_mod_read_word(at) != v) psx_mod_write_word(at, v);
        }
    }
}

/* 0x80024910: the matrix of an object is ready at $a0, its position too. $s1 = the object, $s3 = its type. */
#define TRAFFIC_CAR 3u
static int s_far_car; /* this object is drawn with the smaller numbers; only the game's thread uses it */
static void object_matrix(struct CPUState* cpu, uint32_t a) {
    (void)a;
    const uint32_t object = cpu->gpr[17], matrix = cpu->gpr[4];
    s_far_car = 0;
    if (!s_want || cpu->gpr[19] != TRAFFIC_CAR) return;
    if ((int32_t)psx_mod_read_word(object + 0x30u) <= FINEST_TO) return;
    const uint32_t bits = psx_mod_read_word(psx_mod_read_word(object) + 12u) >> 28; /* 4 = 16 times finer, 0 = plain */
    if (!bits) return;
    for (uint32_t i = 0; i < 9u; i++) {
        const int32_t v = (int16_t)psx_mod_read_half(matrix + i * 2u);
        psx_mod_write_half(matrix + i * 2u, (uint16_t)((v + (1 << (bits - 1u))) >> bits));
    }
    for (uint32_t i = 20u; i < 32u; i += 4u) {
        psx_mod_write_word(matrix + i, (uint32_t)((int32_t)psx_mod_read_word(matrix + i) >> bits));
    }
    s_far_car = 1;
}
/* 0x800318F0: $v0 = the same bits. The faces are sorted by their depth divided by them. */
static void object_depth(struct CPUState* cpu, uint32_t a) {
    (void)a;
    if (s_far_car) cpu->gpr[2] = 0;
}

static void forget(void) {
    s_far_car = 0;
    s_free_before = 0;
    s_full = 0;
}
static void choose(void) {
    s_want = psx_mod_option_bool(!psx_mod_option_is("distant_models", "original"), "RR3D_MODELS");
}
static void activate(void) {
    forget();
    s_most = s_retreats = 0;
    choose();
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
    const int n = snprintf(reply, (size_t)cap, "{\"detailed\":%d,\"full\":%d,\"most\":%u,\"retreats\":%u}", (int)s_want,
                           (int)s_full, (unsigned)s_most, (unsigned)s_retreats);
    return n < cap ? n : cap - 1;
}

PSX_MOD_CONSTRUCTOR(rr3d_register_models) {
    (void)psx_mod_register_command("rr3d_models", command);
    (void)psx_mod_register_activation_plugin(ID, activate);
    (void)psx_mod_register_option_changed_plugin(ID, option_changed);
    (void)psx_mod_register_savestate_plugin(ID, forget);
    (void)psx_mod_register_function_entry_plugin(ID, 0x80021E08u, race_picture);
    (void)psx_mod_register_instruction_plugin(ID, 0x80024910u, 0x8C420000u, object_matrix);
    (void)psx_mod_register_instruction_plugin(ID, 0x800318F0u, 0x24420001u, object_depth);
}
